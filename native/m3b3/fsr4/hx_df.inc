// SPDX-License-Identifier: GPL-3.0-only
// The dark-spot fix (hx_df.comp) in front of HelixSR Model E: the runtime half. Included by helixsr_byof.inc after
// hx_live (its images and sets live there, so hx_byof_release's memset clears them after hx_df_release).
//
// What it does: for an upscaled Model E pair (720p or 1080p in, 1440p or 4K out; never native 1440p), one compute pass
// at render size goes first in every HelixSR block. It reads the game's colour, motion, depth and its own history, writes
// HelixSR's colour input (Model E's descriptors for the game's colour, resource HX_MAX_RES_ID + 2, point at it) and the
// next history. The depth is the game's own image: no memory of the pass's. Two histories, picked by the block's
// parity: the ring has 8 slots, so a slot's parity never changes and its set is made once. The level (OFF / LOW / MED / HIGH, /data/ps5-fg-hx-df-{low,med,high}) is read twice a second
// (f4_poll) and goes into the block's UBO as it is inserted: no HelixSR reset, no game reset, nothing rebuilt. OFF is a
// plain copy (one texel in, one out, no history). Turning it on restarts its own history (one frame, a flag in its UBO).
// Memory: three RGBA16F images at render size (21.1 MiB at 720p, 47.5 MiB at 1080p), made only inside Model E's
// reserved block (inside_only). The block asks for their room on top of Model E's own need, never as part of it: when
// that bigger request is refused, Model E's own is made, as without the pass (hx_df_pool_ensure). Model E's UBOs come
// before the images. If the images, or their sets, cannot be made, Model E runs as before, on the game's colour, and
// the log says so: the pass never fails or refuses a chain.
#if G6_HX_DF
#include "hx_df_spv.h" /* hx_df_spv: glslangValidator -V --target-env vulkan1.1 --vn hx_df_spv hx_df.comp (setup.sh) */

#define HX_DF_FLAG_LOW "/data/ps5-fg-hx-df-low"
#define HX_DF_FLAG_MED "/data/ps5-fg-hx-df-med"
#define HX_DF_FLAG_HIGH "/data/ps5-fg-hx-df-high"
#define HX_DF_UBO_OFF HX_UBO_BYTES /* 8192: a multiple of 256, the UBO offset alignment */
#define HX_DF_UBO_BYTES 256u
#define HX_DF_PARAM_BYTES 64u
static_assert(HX_DF_UBO_OFF % 256u == 0u, "hx_df UBO offset alignment");

/* The levels (OFF has none), each as two rows: at 1080p to 1440p (1.33x) and at 720p to 4K (3x). From the same night
 * input Model E shows 3.4 times the hole area at 3x that it shows at 2x, so the parameters go from the first row to the
 * second with the jump (hx_df_at), 2x at 40% of the way.
 * T detect ratio, S strength, F single-frame firefly ratio (no history; HIGH only), N lifts in a row before a dark texel is
 * accepted, R bright texels of the 5x5 ring for a hole up to 3x3: hx_df.comp's rule away from flat surfaces (v1's).
 * (v2.1 reads 8 of the ring's 16, each counted for two: R and B keep their scale)
 * On flat surfaces (the game's depth): Tp detect ratio against the running mean, Np lifts in a row, B lit neighbours of 24,
 * A the mean's rate, Am its rate while the picture moves (higher: less resampling blur, more left), Q ratio against the
 * darkest mean around (lower: paint and print safer), G the lift's level against the mean */
struct HxDfLevel
{
    float T, S, F, G, Tp, A, Am, Q;
    uint32_t N, R, Np, B;
};
static const HxDfLevel HX_DF_LEVELS[4][2] = {
    {},
    /* LOW: isolated holes and sparse groups */
    {{0.45f, 0.90f, 0.00f, 0.90f, 0.45f, 0.20f, 0.80f, 0.40f, 1u, 14u, 2u, 14u},
     {0.45f, 0.90f, 0.00f, 0.95f, 0.50f, 0.20f, 0.70f, 0.50f, 1u, 14u, 2u, 12u}},
    /* MED: + streaks */
    {{0.50f, 1.00f, 0.00f, 0.90f, 0.50f, 0.15f, 0.70f, 0.50f, 2u, 13u, 3u, 8u},
     {0.50f, 1.00f, 0.00f, 0.95f, 0.60f, 0.15f, 0.60f, 0.70f, 2u, 13u, 4u, 5u}},
    /* HIGH: + dense streaks, shallower and long-lasting holes, single-frame fireflies where there is no history */
    {{0.60f, 1.00f, 0.20f, 0.95f, 0.60f, 0.15f, 0.60f, 0.65f, 2u, 13u, 5u, 5u},
     {0.60f, 1.00f, 0.20f, 1.00f, 0.70f, 0.15f, 0.45f, 0.85f, 2u, 13u, 8u, 3u}},
};
static const char *const HX_DF_NAMES[4] = {"OFF", "LOW", "MED", "HIGH"};

static bool hx_df_ready;   /* the pipeline (F4_PIPE_DF), made with the shared part */
static int hx_df_mode;     /* 0..3, f4_poll from the switches; read by the render thread (hx_df_patch) */
static int hx_df_rt_last;  /* render thread: the level the last patched block ran */
static uint64_t hx_df_rt_blocks[4]; /* render thread: blocks patched per level (the log) */

static inline bool hx_df_pair(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    return lw < ow && lh < oh && ((lw == 1280u && lh == 720u) || (lw == 1920u && lh == 1080u));
}
/* the three images and 4 MiB for their alignment and tiling (rows padded to 64: +1.5 MiB at 720p): what the pair's
 * reservation grows by - 25.1 MiB at 720p, 51.5 MiB at 1080p */
#define HX_DF_SLACK (4u << 20)
static inline uint32_t hx_df_bytes(uint32_t lw, uint32_t lh)
{
    return 3u * lw * lh * 8u + HX_DF_SLACK;
}
/* the switches, the highest wins */
static inline int hx_df_level(bool low, bool med, bool high)
{
    return high ? 3 : med ? 2 : low ? 1 : 0;
}
/* a level at an upscale ratio (output / render width) */
static inline HxDfLevel hx_df_at(int level, float scale)
{
    const HxDfLevel &a = HX_DF_LEVELS[level][0], &b = HX_DF_LEVELS[level][1];
    float w = (scale - 4.0f / 3.0f) * 0.6f; /* 0 at 1.33x, 0.4 at 2x, 1 at 3x */
    w = !(w > 0.0f) ? 0.0f : w > 1.0f ? 1.0f : w; /* no ratio (NaN): the gentle row */
    const auto f = [w](float x, float y) { return x + (y - x) * w; };
    const auto n = [w](uint32_t x, uint32_t y) { return (uint32_t)((float)x + ((float)y - (float)x) * w + 0.5f); };
    return {f(a.T, b.T),   f(a.S, b.S),   f(a.F, b.F), f(a.G, b.G), f(a.Tp, b.Tp),  f(a.A, b.A),
            f(a.Am, b.Am), f(a.Q, b.Q),   n(a.N, b.N), n(a.R, b.R), n(a.Np, b.Np), n(a.B, b.B)};
}
/* the pass's std140 block: vec4 (T, S, F, G), uvec4 (N, R, flags, Np), vec4 (Tp, A, Am, Q), uvec4 (B, 0, 0, 0);
 * flags 1 reset, 2 on */
static inline void hx_df_params(int level, bool reset, float scale, uint8_t out[HX_DF_PARAM_BYTES])
{
    const int l = level < 0 || level > 3 ? 0 : level;
    const HxDfLevel L = hx_df_at(l, scale);
    const float k[4] = {L.T, L.S, L.F, L.G}, m[4] = {L.Tp, L.A, L.Am, L.Q};
    const uint32_t u[4] = {L.N, L.R, (reset ? 1u : 0u) | (l ? 2u : 0u), L.Np}, b[4] = {L.B, 0u, 0u, 0u};
    memcpy(out, k, 16);
    memcpy(out + 16, u, 16);
    memcpy(out + 32, m, 16);
    memcpy(out + 48, b, 16);
}
/* the set of ring slot `i`: which history it reads (and writes the other) - the block's parity, (seq - origin) & 1 */
static inline uint32_t hx_df_parity(uint32_t i, uint64_t origin)
{
    return (uint32_t)((i + F4_RING - (uint32_t)(origin % F4_RING)) & 1u);
}
/* the pass's room in Model E's pool, rounded as the pool is (2 MiB): 26 MiB at 720p, 52 MiB at 1080p; 0 elsewhere.
 * Never part of the pair's own need (V.scratch): admission, the memory retry and the FG budget see Model E alone */
static inline uint64_t hx_df_pool_extra(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    return hx_df_pair(lw, lh, ow, oh) ? ((uint64_t)hx_df_bytes(lw, lh) + 0x1fffffull) & ~0x1fffffull : 0u;
}
static bool hx_df_load_off = true; /* this load: Model E alone - its pool was made without the pass's room */
/* Model E's pool (f4_build_step, the frame worker, a build's first step): with the pass's room when it may run; else, or
 * when that request is refused (largest block, headroom guard, pool creation), Model E's own request, the same as
 * without the pass - the optional pass never refuses Model E. A pool that already holds Model E but not the pass stays
 * as it is (no release for the pass's sake). ensure(need) is f4_pool_ensure's request (its guards unchanged);
 * hx_df_load_off says how it went (hx_df_create reads it) */
template <class F>
static bool hx_df_pool_ensure(bool want, uint64_t base, uint64_t extra, bool pool, uint64_t pool_bytes, F ensure)
{
    hx_df_load_off = true;
    if (want && extra && (!pool || pool_bytes < base || pool_bytes >= base + extra))
    {
        if (ensure(base + extra))
        {
            hx_df_load_off = false;
            return true;
        }
        F4L("HX dark-spot fix: Model E's pool with its %.1f MiB refused - Model E alone this load\n",
            (double)extra / 1048576.0);
    }
    else if (want && extra)
        F4L("HX dark-spot fix: the pool holds Model E alone (%.1f MiB) - not on this load\n",
            (double)pool_bytes / 1048576.0);
    return ensure(base);
}

#ifndef HX_DF_HOST_TEST
static void hx_df_poll(void)
{
    const int m = hx_df_level(sw_on(HX_DF_FLAG_LOW), sw_on(HX_DF_FLAG_MED), sw_on(HX_DF_FLAG_HIGH));
    if (m == __atomic_load_n(&hx_df_mode, __ATOMIC_ACQUIRE))
        return;
    __atomic_store_n(&hx_df_mode, m, __ATOMIC_RELEASE);
    F4L("HX dark-spot fix: %s picked (live, no reset)\n", HX_DF_NAMES[m]);
}

/* the chain's images and views; the sets go back with the pool */
static void hx_df_release(void)
{
    for (int i = 2; i >= 0; --i)
    {
        if (hx_live.df_view[i])
            vkDestroyImageView(g_f4.dev, hx_live.df_view[i], nullptr);
        if (hx_live.df_image[i])
            vmaDestroyImage(g_f4.va, hx_live.df_image[i], hx_live.df_alloc[i]);
        hx_live.df_view[i] = VK_NULL_HANDLE;
        hx_live.df_image[i] = VK_NULL_HANDLE;
        hx_live.df_alloc[i] = VK_NULL_HANDLE;
    }
    for (uint32_t i = 0; i < F4_RING; ++i)
        hx_live.df_sets[i] = VK_NULL_HANDLE;
    hx_live.df_gx = hx_live.df_gy = 0u;
    hx_live.df_scale = 0.0f;
    hx_live.df_on = false;
}

/* this load may make the pass: the pipeline, the descriptor pool's room, the memory pool's room, an upscaled pair */
static bool hx_df_wanted(const HxBundleView &v)
{
    return hx_df_ready && hx_live.df_fits && !hx_df_load_off && hx_df_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh);
}
/* hx_byof_resources, after the UBOs: the images, inside the reserved block only. false: no pass (logged) */
static bool hx_df_create(const HxBundleView &v)
{
    hx_live.df_on = false;
    if (!hx_df_wanted(v))
        return false;
    static const char *const what[3] = {"HX dark-spot input", "HX dark-spot hist 0", "HX dark-spot hist 1"};
    for (int i = 0; i < 3; ++i)
    {
        if (!f4_image(v.hdr.lw, v.hdr.lh, VK_FORMAT_R16G16B16A16_SFLOAT, true, true, &hx_live.df_image[i],
                      &hx_live.df_alloc[i], &hx_live.df_view[i], what[i], VK_NULL_HANDLE, true))
        {
            F4L("HX dark-spot fix: no room for its images in the reserved block - Model E runs without it\n");
            hx_df_release();
            return false;
        }
        void *ptr = nullptr;
        if (vmaMapMemory(g_f4.va, hx_live.df_alloc[i], &ptr) != VK_SUCCESS)
        {
            F4L("HX dark-spot fix: its image %d could not be mapped - Model E runs without it\n", i);
            hx_df_release();
            return false;
        }
        VkMemoryRequirements req = {};
        vkGetImageMemoryRequirements(g_f4.dev, hx_live.df_image[i], &req);
        memset(ptr, 0, req.size); /* zero: a valid history of black, strikes 0 - never a NaN read */
        ps5vk_flush_cpu_cache(ptr, req.size);
        vmaUnmapMemory(g_f4.va, hx_live.df_alloc[i]);
    }
    return true;
}

/* hx_byof_resources: Model E's ring of UBOs first - mandatory, sized for the pass's 256 bytes after HelixSR's 8 KiB when
 * it may run, zeroed and flushed whole - then the pass's images, optional: they can never take the UBOs' room. false: a
 * UBO failed (Model E's own failure, as without the pass; no image of the pass is made by then) */
static bool hx_df_ubos_then_images(const HxBundleView &v)
{
    const uint32_t bytes = hx_df_wanted(v) ? HX_DF_UBO_OFF + HX_DF_UBO_BYTES : HX_UBO_BYTES;
    for (uint32_t i = 0; i < F4_RING; i++)
    {
        if (!f4_buffer(bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &g_f4.ubo[i], &g_f4.ubo_a[i], &g_f4.ubo_map[i],
                       "HelixSR constants"))
            return false;
        memset(g_f4.ubo_map[i], 0, bytes);
        ps5vk_flush_cpu_cache(g_f4.ubo_map[i], bytes);
    }
    hx_df_create(v); /* false: Model E reads the game's colour (hx_df_setup logs why) */
    return true;
}

/* hx_byof_resources, last (the UBOs made, the origin known): one set per ring slot. false: no pass (the images go) */
static bool hx_df_descriptors(void)
{
    for (uint32_t i = 0; i < F4_RING; ++i)
    {
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = g_f4.dpool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &g_f4.dsl[F4_PIPE_DF];
        if (vkAllocateDescriptorSets(g_f4.dev, &ai, &hx_live.df_sets[i]) != VK_SUCCESS)
        {
            hx_live.df_sets[i] = VK_NULL_HANDLE;
            return false;
        }
        const uint32_t par = hx_df_parity(i, hx_live.origin);
        VkDescriptorBufferInfo bi = {g_f4.ubo[i], HX_DF_UBO_OFF, HX_DF_PARAM_BYTES};
        VkDescriptorImageInfo ii[6] = {};
        ii[0].imageView = g_f4.dview[2];                    /* 1: the game's colour */
        ii[1].imageView = g_f4.dview[0];                    /* 2: its motion */
        ii[2].imageView = hx_live.df_view[1u + (par ^ 1u)]; /* 3: the last block's history */
        ii[3].imageView = hx_live.df_view[0];               /* 4: HelixSR's colour input */
        ii[4].imageView = hx_live.df_view[1u + par];        /* 5: this block's history */
        ii[5].imageView = g_f4.dview[1];                    /* 6: the game's depth */
        VkWriteDescriptorSet w[7] = {};
        for (uint32_t j = 0; j < 7; ++j)
        {
            w[j].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[j].dstSet = hx_live.df_sets[i];
            w[j].dstBinding = j;
            w[j].descriptorCount = 1;
            w[j].descriptorType = j == 0             ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                  : j <= 3 || j == 6 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                                                     : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            if (j == 0)
                w[j].pBufferInfo = &bi;
            else
            {
                ii[j - 1].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
                if (!ii[j - 1].imageView)
                    return false;
                w[j].pImageInfo = &ii[j - 1];
            }
        }
        vkUpdateDescriptorSets(g_f4.dev, 7, w, 0, nullptr);
    }
    return true;
}

/* hx_byof_resources: after the UBOs and the origin. Never fails the chain */
static void hx_df_setup(const HxBundleView &v)
{
    if (!hx_live.df_view[0])
    {
        if (hx_df_ready && hx_df_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh))
            F4L("HX dark-spot fix: not on this chain (%s)\n",
                !hx_live.df_fits  ? "the descriptor pool has no room for its sets"
                : hx_df_load_off ? "Model E's memory pool was made without its room"
                                 : "no memory for its images");
        return;
    }
    if (!hx_df_descriptors())
    {
        F4L("HX dark-spot fix: its sets could not be made - Model E runs without it\n");
        hx_df_release();
        return;
    }
    hx_live.df_gx = (v.hdr.lw + 7u) / 8u;
    hx_live.df_gy = (v.hdr.lh + 7u) / 8u;
    hx_live.df_scale = (float)v.hdr.ow / (float)v.hdr.lw; /* the render thread's hx_df_patch: v is gone by then */
    hx_live.df_on = true; /* its first block is HelixSR's phase 0: a reset, which restarts the pass's history too */
    F4L("HX dark-spot fix ready: v2.1, %ux%u, jump %.2fx, 3 x RGBA16F (%.1f MiB) in the reserved block, level %s (live)\n",
        v.hdr.lw, v.hdr.lh, (double)hx_live.df_scale, (double)(3ull * v.hdr.lw * v.hdr.lh * 8ull) / 1048576.0,
        HX_DF_NAMES[__atomic_load_n(&hx_df_mode, __ATOMIC_ACQUIRE)]);
}

/* the frame worker, in hx_byof_record_slot: the pass goes first. Returns the dispatches it recorded (0 or 1) */
static int hx_df_record(VkCommandBuffer cmd, uint32_t i, f4_slot &s)
{
    s.hx_df = hx_live.df_on && hx_live.df_sets[i] != VK_NULL_HANDLE && hx_live.df_gx && hx_live.df_gy;
    if (!s.hx_df)
        return 0;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[F4_PIPE_DF]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[F4_PIPE_DF], 0, 1, &hx_live.df_sets[i], 0,
                            nullptr);
    vkCmdDispatch(cmd, hx_live.df_gx, hx_live.df_gy, 1);
    return 1;
}

/* the render thread, as the block goes in (its UBO is this block's alone): the level now; the pass's own history
 * restarts with HelixSR's (reset) and when it was OFF on the block before */
static void hx_df_patch(uint8_t *u, bool reset)
{
    const int level = __atomic_load_n(&hx_df_mode, __ATOMIC_ACQUIRE);
    alignas(16) uint8_t p[HX_DF_PARAM_BYTES];
    hx_df_params(level, reset || hx_df_rt_last == 0, hx_live.df_scale, p);
    memcpy(u + HX_DF_UBO_OFF, p, sizeof(p));
    ps5vk_flush_cpu_cache(u + HX_DF_UBO_OFF, sizeof(p));
    if (level != hx_df_rt_last)
        F4L("HX dark-spot fix: blocks now at %s (before: %s, %llu / %llu / %llu / %llu blocks OFF / LOW / MED / HIGH)\n",
            HX_DF_NAMES[level], HX_DF_NAMES[hx_df_rt_last], (unsigned long long)hx_df_rt_blocks[0],
            (unsigned long long)hx_df_rt_blocks[1], (unsigned long long)hx_df_rt_blocks[2],
            (unsigned long long)hx_df_rt_blocks[3]);
    hx_df_rt_last = level;
    hx_df_rt_blocks[level]++;
}
#endif /* !HX_DF_HOST_TEST */
#endif /* G6_HX_DF */
