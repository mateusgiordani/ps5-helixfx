// SPDX-License-Identifier: GPL-3.0-only
// Prism5's FSR 3.1.6 upscaler in our compute chain (family 6, mode 7): an experiment, no menu row.
// The shaders are from Prism5 with optimized upscale and RCAS (prism5/README.md: AMD FidelityFX SDK 2.4.0 under MIT, HSgod & Prism5
// Contributors, ps5-vicefx). The resources, bindings and constants below follow Prism5's src/gpu/backends_upscale.c
// (GPL-3.0-or-later). This file is included by fsr4_f4.inc after the HelixSR runtimes and uses hx_finish.inc's compile.
//
// On: /data/ps5-fg-upscaler-prism5-fsr31 with Upscaler = GAME TAA (/data/ps5-fg-upscaler-taa). Every other upscaler
// wins over it, and a launch without "Keep after restart" clears it. Off skips pipeline compilation and the
// dedicated pool. The canonical binary still carries the rows and compressed shaders.
//
// One block, on the game's images:
//   exp      1x1        colour -> the 4x1 exposure state; may raise the reset word of the block's own constants
//   prepare  prep grid  colour, depth, motion, exposure -> dilated motion + luma, dilated depth[cur]
//   react    prep grid  those, depth[prev], luma[prev] -> masks, luma[cur]
//   upscale  output     colour, depth, motion, masks, history[prev], exposure -> the game's output, history[cur]
//   rcas     output     history[cur], exposure -> the game's output; only while Sharpness or Color is on
// cur is the ring slot's parity: consecutive blocks alternate, and any other step between two blocks is a reset.
#if G6_PRISM5_FSR31
#include "prism5_fsr31_spv.h"

#define P5_FSR31_FLAG "/data/ps5-fg-upscaler-prism5-fsr31"
#define P5_FAMILY 6
#define P5_MODE (P5_FAMILY + 1)
#define P5_UBO_BYTES 128u /* OptiUpscaleUbo: our 112-byte block, then prep_wh, reactive_scale, fsr_flags, 0 */
#define P5_SOFT_RESET 16u  /* fsr_flags: the history starts over, the exposure does not (OPTI_FSR_FLAG_SOFT_RESET) */

enum { P5_EXP, P5_PREPARE, P5_REACT, P5_UPSCALE, P5_RCAS, P5_PASSES };
enum { P5_HIST0, P5_HIST1, P5_MV_LUMA, P5_DEPTH0, P5_DEPTH1, P5_MASKS, P5_LUMA0, P5_LUMA1, P5_STATE, P5_IMAGES };
static_assert(P5_PASSES <= F4_KMAX, "the chain's pipelines are g_f4.pipe[0..4]");
static_assert(F4_RING % 2u == 0u, "a slot's parity must be its block's");

static struct
{
    VkImage img[P5_IMAGES];
    VmaAllocation mem[P5_IMAGES];
    VkImageView view[P5_IMAGES];
    VkSampler linear;
    VkDescriptorPool dpool; /* its own: 24 combined samplers, and the shared pool has 8 */
    VkDescriptorSet set[F4_RING][P5_PASSES];
    bool rcas; /* its pipeline compiled: Sharpness and Color work */
} p5_live;

struct P5Image
{
    uint32_t w, h, texel;
    VkFormat fmt;
    const char *what;
};
/* fsr31_compute_prep_tiers, tier 0: half the render, 640x360 to 1280x720 */
static inline constexpr uint32_t p5_prep(uint32_t render, uint32_t lo, uint32_t hi)
{
    const uint32_t half = (render + 1u) / 2u;
    return half < lo ? lo : half > hi ? hi : half;
}
static inline constexpr uint32_t p5_prep_w(uint32_t lw) { return p5_prep(lw, 640u, 1280u); }
static inline constexpr uint32_t p5_prep_h(uint32_t lh) { return p5_prep(lh, 360u, 720u); }
static P5Image p5_image(int i, uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    const uint32_t pw = p5_prep_w(lw), ph = p5_prep_h(lh);
    switch (i)
    {
    case P5_HIST0: return {ow, oh, 8u, VK_FORMAT_R16G16B16A16_SFLOAT, "prism5 history 0"};
    case P5_HIST1: return {ow, oh, 8u, VK_FORMAT_R16G16B16A16_SFLOAT, "prism5 history 1"};
    case P5_MV_LUMA: return {pw, ph, 8u, VK_FORMAT_R16G16B16A16_SFLOAT, "prism5 motion+luma"};
    case P5_DEPTH0: return {pw, ph, 4u, VK_FORMAT_R32_SFLOAT, "prism5 depth 0"};
    case P5_DEPTH1: return {pw, ph, 4u, VK_FORMAT_R32_SFLOAT, "prism5 depth 1"};
    case P5_MASKS: return {pw, ph, 4u, VK_FORMAT_R8G8B8A8_UNORM, "prism5 masks"};
    case P5_LUMA0: return {pw, ph, 4u, VK_FORMAT_R8G8B8A8_UNORM, "prism5 luma 0"};
    case P5_LUMA1: return {pw, ph, 4u, VK_FORMAT_R8G8B8A8_UNORM, "prism5 luma 1"};
    default: return {4u, 1u, 4u, VK_FORMAT_R32_SFLOAT, "prism5 exposure"};
    }
}
/* as ps5vk lays them out: rows of whole 256 bytes (ps5vk_image.c), each constants buffer in 256 */
static uint32_t p5_bytes(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    uint32_t n = F4_RING * 256u;
    for (int i = 0; i < P5_IMAGES; i++)
    {
        const P5Image m = p5_image(i, lw, lh, ow, oh);
        n += ((m.w * m.texel + 255u) & ~255u) * m.h;
    }
    return n;
}
/* the chain's whole block: 66 / 74 / 136 / 144 MiB. The sizes above are exact, so 2 MiB of room is enough */
static uint64_t p5_pool_bytes(uint32_t need)
{
    return ((uint64_t)need + (2u << 20) + 0x1fffffull) & ~0x1fffffull;
}
static void p5_rows(void)
{
    static const struct
    {
        const char *name, *what;
        uint32_t lw, lh, ow, oh;
    } rows[P5_FSR31_NVAR] = {
        {"prism5_fsr31_1440p", "Prism5 FSR 3.1.6, 720p -> 1440p", 1280, 720, 2560, 1440},
        {"prism5_fsr31_1440q", "Prism5 FSR 3.1.6, 1080p -> 1440p", 1920, 1080, 2560, 1440},
        {"prism5_fsr31_4k720", "Prism5 FSR 3.1.6, 720p -> 4K", 1280, 720, 3840, 2160},
        {"prism5_fsr31_4k1080", "Prism5 FSR 3.1.6, 1080p -> 4K", 1920, 1080, 3840, 2160},
    };
    for (int i = 0; i < P5_FSR31_NVAR; i++)
    {
        f4_variant &V = f4_var_tab[F4_P5_AT + i];
        V = {};
        V.name = rows[i].name;
        V.what = rows[i].what;
        V.family = P5_FAMILY;
        V.lw = rows[i].lw, V.lh = rows[i].lh, V.ow = rows[i].ow, V.oh = rows[i].oh;
        V.scratch = p5_bytes(V.lw, V.lh, V.ow, V.oh);
        V.nk = P5_PASSES;
    }
}

/* ---- the bindings, by pass. P5_CUR and P5_PREV: the pair's image of this block and of the last one ---- */
static constexpr uint16_t P5_CUR = 0x100, P5_PREV = 0x200, P5_GAME = 0x400 /* + g_f4.dview's index */, P5_UBO = 0x800;
struct P5Bind
{
    uint8_t type;
    uint16_t what;
};
#define P5_T VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
#define P5_C VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
#define P5_S VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
#define P5_U VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
#define P5_B VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
enum { P5_G_MOTION = P5_GAME, P5_G_DEPTH, P5_G_COLOUR, P5_G_OUT };
static const struct
{
    const char *name;
    uint32_t n;
    P5Bind b[9];
} P5_PASS[P5_PASSES] = {
    {"p5 exp", 3, {{P5_T, P5_G_COLOUR}, {P5_S, P5_STATE}, {P5_B, P5_UBO}}},
    {"p5 prepare", 7,
     {{P5_T, P5_G_COLOUR}, {P5_T, P5_G_DEPTH}, {P5_T, P5_G_MOTION}, {P5_T, P5_STATE}, {P5_U, P5_UBO},
      {P5_S, P5_MV_LUMA}, {P5_S, P5_CUR | P5_DEPTH0}}},
    {"p5 react", 7,
     {{P5_T, P5_MV_LUMA}, {P5_T, P5_CUR | P5_DEPTH0}, {P5_T, P5_PREV | P5_DEPTH0}, {P5_C, P5_PREV | P5_LUMA0},
      {P5_U, P5_UBO}, {P5_S, P5_MASKS}, {P5_S, P5_CUR | P5_LUMA0}}},
    {"p5 upscale", 9,
     {{P5_T, P5_G_COLOUR}, {P5_T, P5_G_DEPTH}, {P5_T, P5_G_MOTION}, {P5_C, P5_MASKS}, {P5_C, P5_PREV | P5_HIST0},
      {P5_T, P5_STATE}, {P5_U, P5_UBO}, {P5_S, P5_G_OUT}, {P5_S, P5_CUR | P5_HIST0}}},
    {"p5 rcas", 4, {{P5_T, P5_CUR | P5_HIST0}, {P5_T, P5_STATE}, {P5_S, P5_G_OUT}, {P5_U, P5_UBO}}},
};
static VkImageView p5_view(uint32_t what, uint32_t slot)
{
    if (what & P5_GAME)
        return g_f4.dview[what & 3u];
    const uint32_t odd = what & P5_CUR ? slot & 1u : what & P5_PREV ? ~slot & 1u : 0u;
    return p5_live.view[(what & 0xffu) + odd];
}

static void f4_variant_fail(const char *why, bool mem, bool pool_failure); /* fsr4_f4.inc, further down */
static bool p5_compile(int k)
{
    HxkStageMeta meta = {};
    meta.nb = P5_PASS[k].n;
    for (uint32_t i = 0; i < meta.nb; i++)
        meta.b[i] = {i, (VkDescriptorType)P5_PASS[k].b[i].type, 1};
    const uint32_t words = g_prism5_fsr31_spv_words[k];
    uint32_t *const code = (uint32_t *)malloc(words * 4u);
    const bool ok = code && spv_inflate::unpack(g_prism5_fsr31_spv_packed[k], (uint8_t *)code, words * 4u) &&
                    hxk_f4_compile_to(&g_f4.dsl[k], &g_f4.pl[k], &g_f4.pipe[k], P5_PASS[k].name, code, words, meta, 0u);
    free(code);
    return ok;
}
/* every image and buffer inside the chain's reserved block. false: f4_variant_destroy takes back what was made */
static bool p5_resources(const f4_variant &V)
{
    for (int i = 0; i < P5_IMAGES; i++)
    {
        const P5Image m = p5_image(i, V.lw, V.lh, V.ow, V.oh);
        if (!f4_image(m.w, m.h, m.fmt, true, true, &p5_live.img[i], &p5_live.mem[i], &p5_live.view[i], m.what,
                      VK_NULL_HANDLE, true))
            return false;
    }
    /* the exposure state names the build that wrote it (texel 3): never a number an older chain left in this memory */
    void *state = nullptr;
    if (vmaMapMemory(g_f4.va, p5_live.mem[P5_STATE], &state) != VK_SUCCESS)
        return false;
    memset(state, 0, 16);
    ps5vk_flush_cpu_cache(state, 16);
    vmaUnmapMemory(g_f4.va, p5_live.mem[P5_STATE]);
    for (uint32_t i = 0; i < F4_RING; i++)
    {
        if (!f4_buffer(256u, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &g_f4.ubo[i],
                       &g_f4.ubo_a[i], &g_f4.ubo_map[i], "prism5 constants", true))
            return false;
        memset(g_f4.ubo_map[i], 0, 256u);
        ps5vk_flush_cpu_cache(g_f4.ubo_map[i], 256u);
    }
    return true;
}
static bool p5_descriptors(void)
{
    VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sc.maxLod = VK_LOD_CLAMP_NONE;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &p5_live.linear) != VK_SUCCESS)
    {
        p5_live.linear = VK_NULL_HANDLE;
        return false;
    }
    VkDescriptorPoolSize ps[5] = {{P5_T, 0}, {P5_C, 0}, {P5_S, 0}, {P5_U, 0}, {P5_B, 0}};
    for (const auto &p : P5_PASS)
        for (uint32_t i = 0; i < p.n; i++)
            for (auto &s : ps)
                s.descriptorCount += s.type == p.b[i].type ? F4_RING : 0u;
    VkDescriptorPoolCreateInfo dci = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dci.maxSets = F4_RING * P5_PASSES;
    dci.poolSizeCount = 5;
    dci.pPoolSizes = ps;
    if (vkCreateDescriptorPool(g_f4.dev, &dci, nullptr, &p5_live.dpool) != VK_SUCCESS)
    {
        p5_live.dpool = VK_NULL_HANDLE;
        return false;
    }
    for (uint32_t slot = 0; slot < F4_RING; slot++)
        for (int k = 0; k < P5_PASSES; k++)
        {
            if (k == P5_RCAS && !p5_live.rcas)
                continue;
            VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = p5_live.dpool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &g_f4.dsl[k];
            VkDescriptorSet &set = p5_live.set[slot][k];
            if (vkAllocateDescriptorSets(g_f4.dev, &ai, &set) != VK_SUCCESS)
            {
                set = VK_NULL_HANDLE;
                return false;
            }
            for (uint32_t i = 0; i < P5_PASS[k].n; i++)
            {
                const P5Bind &b = P5_PASS[k].b[i];
                if (b.what == P5_UBO)
                    hxk_f4_wbuf(set, i, (VkDescriptorType)b.type, g_f4.ubo[slot], 0, P5_UBO_BYTES);
                else
                    hxk_f4_wimg(set, i, (VkDescriptorType)b.type, p5_view(b.what, slot),
                                b.type == P5_C ? p5_live.linear : (VkSampler)VK_NULL_HANDLE);
            }
        }
    return true;
}
/* one step of the build (f4_build_step): a pipeline, the memory, the sets. true: the chain is whole */
static bool p5_build_step(const f4_variant &V)
{
    const int k = g_f4.step++;
    if (k == 0)
        F4L("chain %s (%s): building, prep grid %ux%u; GAME TAA shows meanwhile\n", V.name, V.what, p5_prep_w(V.lw),
            p5_prep_h(V.lh));
    if (k < V.nk)
    {
        const bool ok = p5_compile(k);
        if (k == P5_RCAS)
        {
            p5_live.rcas = ok;
            if (!ok)
                F4L("prism5_fsr31: RCAS did not compile - Sharpness and Color do nothing on this chain\n");
        }
        else if (!ok)
            f4_variant_fail("a shader did not compile", false, false);
        return false;
    }
    if (k == V.nk)
    {
        const uint64_t t0 = tsc();
        const bool ok = p5_resources(V);
        g_f4_load.memory_ns += TSC_NS(t0, tsc());
        if (!ok)
            f4_variant_fail("its memory could not be allocated", true, false);
        return false;
    }
    if (!p5_descriptors())
    {
        f4_variant_fail("descriptor sets", false, false);
        return false;
    }
    F4L("prism5_fsr31 LIVE %ux%u -> %ux%u: %d pipelines, %.1f MiB in a %.1f MiB pool, RCAS %s\n", V.lw, V.lh, V.ow, V.oh,
        V.nk - (p5_live.rcas ? 0 : 1), (double)g_f4.bytes / 1048576.0, (double)g_f4.pool_bytes / 1048576.0, p5_live.rcas ? "ready" : "missing");
    return true;
}
/* f4_variant_destroy, before the pool goes: the pipelines and the constants are its own to free */
static void p5_release(void)
{
    if (p5_live.dpool)
        vkDestroyDescriptorPool(g_f4.dev, p5_live.dpool, nullptr);
    if (p5_live.linear)
        vkDestroySampler(g_f4.dev, p5_live.linear, nullptr);
    for (int i = 0; i < P5_IMAGES; i++)
    {
        if (p5_live.view[i])
            vkDestroyImageView(g_f4.dev, p5_live.view[i], nullptr);
        if (p5_live.img[i])
            vmaDestroyImage(g_f4.va, p5_live.img[i], p5_live.mem[i]);
    }
    p5_live = {};
}

/* The exposure barrier. opti_exp stores the reset word (constants word 18) with a buffer store; prepare, react, upscale
 * and rcas read those constants with scalar loads. So the dependency is a shader write to a UNIFORM read, which Prism5's
 * barrier leaves out. Two halves, and the PS5 needs the second:
 *   - p5_barrier names it to Vulkan. ps5vk records nothing for a pipeline barrier (ps5vk_CmdPipelineBarrier2 is empty);
 *   - its own barrier behind every dispatch drops the vector caches only (GLV, GL1). f4_build_slot puts p5_scalar_inv
 *     behind the exposure's: GLK_INV | GLV_INV | GL1_INV, the words the game itself records and Model K's chain runs
 *     (helixsr_k_f4.inc k_hxk_scalar_inv). It also covers the CPU's own write of the constants. */
static const uint32_t p5_scalar_inv[8] = {0xc0065800u, 0x80000000u, 0u, 0u, 0u, 0u, 0x19u, 0x00020380u};
static void p5_barrier(VkCommandBuffer cmd)
{
    VkMemoryBarrier b = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_UNIFORM_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0,
                         nullptr, 0, nullptr);
}
/* block `seq`, recorded ahead by the worker. Returns its dispatches; *rcas: the last one is RCAS */
static int p5_record_slot(VkCommandBuffer cmd, uint64_t seq, const f4_variant &V, bool *rcas)
{
    const uint32_t slot = (uint32_t)(seq % F4_RING);
    *rcas = p5_live.rcas && (f4_sharp_now() != 0 || f4_color_now() != 0);
    const int n = *rcas ? P5_PASSES : P5_RCAS;
    for (int k = 0; k < n; k++)
    {
        const uint32_t w = k == P5_EXP ? 1u : k <= P5_REACT ? p5_prep_w(V.lw) : V.ow;
        const uint32_t h = k == P5_EXP ? 1u : k <= P5_REACT ? p5_prep_h(V.lh) : V.oh;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[k]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[k], 0, 1, &p5_live.set[slot][k], 0, nullptr);
        vkCmdDispatch(cmd, (w + 7u) / 8u, (h + 7u) / 8u, 1);
        p5_barrier(cmd);
    }
    return n;
}

/* the block's constants, OptiUpscaleUbo, from what the render thread knows (P5Frame, fsr4_f4.inc). The game's motion is in render pixels and points from here to where the pixel
 * was: raw / render size is Prism5's prev_uv - uv, no sign to turn. Its depth is reversed. Its colour is scene-linear and
 * so is the output (the game's post and tonemap come after): no transfer for HDR or SDR, pre-exposure 1 */
static void p5_constants(uint32_t w[32], const P5Frame &f)
{
    const float OW = (float)f.ow, OH = (float)f.oh, LW = (float)f.lw, LH = (float)f.lh;
    const float head[16] = {1.0f / OW,    1.0f / OH,    OW / LW, OH / LH, LW / OW, LH / OH, f.jx, f.jy,
                            f.mv / LW, f.mv / LH, OW,      OH,      LW,      LH,      0.0f, 0.0f};
    const float one = 1.0f;
    memset(w, 0, P5_UBO_BYTES);
    memcpy(w, head, sizeof(head));
    w[16] = f.ow, w[17] = f.oh;
    w[18] = f.reset ? 1u : 0u;
    w[19] = f.lw, w[20] = f.lh;
    memcpy(w + 21, &one, 4); /* pre-exposure, now and on the last frame */
    memcpy(w + 22, &one, 4);
    w[23] = 2u | 4u; /* keep the output's alpha; reversed depth */
    memcpy(w + 24, &f.sharp, 4);
    w[25] = f.grade;
    w[26] = f.build;
    w[28] = p5_prep_h(f.lh) << 16 | p5_prep_w(f.lw);
    memcpy(w + 29, &one, 4); /* reactive scale */
    w[30] = 2u /* the exposure kernel's exposure */ | (f.reset && !f.hard ? P5_SOFT_RESET : 0u);
}
static void p5_patch_ubo(uint8_t *u, const P5Frame &f)
{
    uint32_t w[32];
    p5_constants(w, f);
    memcpy(u, w, P5_UBO_BYTES);
    ps5vk_flush_cpu_cache(u, P5_UBO_BYTES);
}
#endif /* G6_PRISM5_FSR31 */
