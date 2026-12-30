// SPDX-License-Identifier: GPL-3.0-only
// Host test of the HX dark-spot fix's runtime (fsr4/hx_df.inc) with fake Vulkan objects, under ASan + UBSan:
//   - the pure parts: the std140 parameter block (golden values), the levels at each upscale ratio, the switches, the pairs, the bytes, parity;
//   - images and sets: every failure point gives "no pass" and leaks nothing; success makes 3 images, 8 sets, the right
//     views per binding (the game's depth at 6), the UBO at 8192 (256-aligned) for 64 bytes; the grid and the ratio outlive
//     hx_live.view (zeroed once the pack is closed);
//   - the shader itself, run on the host from its own source (hx_df_glsl.h): test_shader;
//   - a 60k-block fuzz of skips, resets and live toggles: the read history is always the one the block before wrote
//     whenever the pass does not restart, the pass restarts with HelixSR's reset and after OFF, OFF is a copy, the
//     toggle never touches HelixSR's part of the UBO;
//   - release: no handle left, twice is fine;
//   - the memory (MUST-FIX 1): Model E's pool asks for the pass's room on top of its own need; a refusal (largest block,
//     the 80 MiB guard, pool creation) gives Model E's own request, unchanged; an existing Model E pool is kept; the UBOs
//     come before the images, an overrun leaves the pass out, a UBO failure is Model E's own with no image made; every
//     UBO zeroed and flushed whole (NIT 3); 720p and 1080p, 1440p and 4K; 0 leaks;
//   - the real SPIR-V (hx_df_spv.h from hx_df.comp): the Wave32 generator tag, local size 8x8x1, set 0 bindings 0..6 with the expected kinds,
//     2 storage images (RGBA16F), no workgroup memory, only Shader / ImageQuery capabilities;
//   - the real Model E packs given as arguments: the chain's sets plus the pass's fit the descriptor pool, and every
//     descriptor of the game's colour (HX_MAX_RES_ID + 2) is a sampled image (so the redirect is whole).
//   bash native/m3b3/fsr4/tests/run_hx_df_test.sh [packs...]
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>
#include "hx_bundle.h"

static int g_fail = 0;
#define CHECK(c, ...)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
            g_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

/* ---- the fakes hx_df.inc needs ---- */
#define G6_HX_DF 1
#define F4_RING 8u
#define F4_KMAX 24
#define F4_PIPE_DF (F4_KMAX + 3)
static std::string g_log;
#define F4L(...)                                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        char b_[512];                                                                                                  \
        snprintf(b_, sizeof(b_), __VA_ARGS__);                                                                         \
        g_log += b_;                                                                                                   \
    } while (0)
typedef struct VmaAllocation_T *VmaAllocation;
typedef struct VmaAllocator_T *VmaAllocator;
typedef struct VmaPool_T *VmaPool;
static struct
{
    VkDevice dev;
    VmaAllocator va;
    VkDescriptorPool dpool;
    VkDescriptorSetLayout dsl[F4_KMAX + 4];
    VkPipeline pipe[F4_KMAX + 4];
    VkPipelineLayout pl[F4_KMAX + 4];
    VkBuffer ubo[F4_RING];
    VmaAllocation ubo_a[F4_RING];
    void *ubo_map[F4_RING];
    VkImageView dview[4];
} g_f4;
struct f4_slot
{
    uint32_t hx_phase;
    bool hx_df;
};
static struct
{
    HxBundleView view;
    uint64_t origin;
    VkImage df_image[3];
    VmaAllocation df_alloc[3];
    VkImageView df_view[3];
    VkDescriptorSet df_sets[F4_RING];
    uint32_t df_gx, df_gy;
    float df_scale;
    bool df_fits, df_on;
} hx_live;

static std::set<uint64_t> g_live; /* every handle made and not yet destroyed */
static uint64_t g_next = 0x1000;
static int g_fail_image = -1, g_fail_map = -1, g_fail_set = -1, g_images = 0, g_maps = 0, g_sets = 0;
static bool g_inside_seen = true;
/* the memory pool's room (test_memory): -1 unlimited; else what images and buffers may still take, as VMA would */
static int64_t g_pool_left = -1;
static uint64_t img_bytes(uint32_t w, uint32_t h) /* rows padded to 64, 64 KiB aligned (the reservation's model) */
{
    return ((uint64_t)w * ((h + 63u) / 64u * 64u) * 8u + 65535u) / 65536u * 65536u;
}
static bool pool_take(uint64_t n)
{
    if (g_pool_left < 0)
        return true;
    if ((int64_t)n > g_pool_left)
        return false;
    g_pool_left -= (int64_t)n;
    return true;
}
static uint32_t g_img_w = 0, g_img_h = 0;
static std::map<uint64_t, std::vector<uint8_t>> g_mem;
template <class T> static T mk() { g_live.insert(++g_next); return (T)(uintptr_t)g_next; }
static void gone(uint64_t h)
{
    CHECK(g_live.erase(h) == 1, "destroyed twice or never made: %llx", (unsigned long long)h);
}
static bool f4_image(uint32_t w, uint32_t h, VkFormat fmt, bool storage, bool sampled, VkImage *img, VmaAllocation *a,
                     VkImageView *view, const char *, VmaPool first = VK_NULL_HANDLE, bool inside_only = false,
                     bool use_pool = true, VkImageUsageFlags extra = 0)
{
    g_inside_seen = g_inside_seen && inside_only && use_pool && first == VK_NULL_HANDLE && !extra;
    CHECK(fmt == VK_FORMAT_R16G16B16A16_SFLOAT && storage && sampled, "image kind");
    g_img_w = w, g_img_h = h;
    if (g_images++ == g_fail_image || !pool_take(img_bytes(w, h)))
    {
        *img = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *view = VK_NULL_HANDLE;
        return false;
    }
    *img = mk<VkImage>();
    *a = mk<VmaAllocation>();
    *view = mk<VkImageView>();
    g_mem[(uint64_t)(uintptr_t)*a].assign((size_t)w * h * 8u, 0xcd);
    return true;
}
static VkResult vmaMapMemory(VmaAllocator, VmaAllocation a, void **p)
{
    if (g_maps++ == g_fail_map)
        return VK_ERROR_MEMORY_MAP_FAILED;
    *p = g_mem[(uint64_t)(uintptr_t)a].data();
    return VK_SUCCESS;
}
static void vmaUnmapMemory(VmaAllocator, VmaAllocation) {}
void vkGetImageMemoryRequirements(VkDevice, VkImage, VkMemoryRequirements *r)
{
    *r = {};
    r->size = (VkDeviceSize)g_img_w * g_img_h * 8u;
}
static void vmaDestroyImage(VmaAllocator, VkImage i, VmaAllocation a)
{
    gone((uint64_t)(uintptr_t)i);
    gone((uint64_t)(uintptr_t)a);
    g_mem.erase((uint64_t)(uintptr_t)a);
}
void vkDestroyImageView(VkDevice, VkImageView v, const VkAllocationCallbacks *) { gone((uint64_t)(uintptr_t)v); }
struct FakeSet
{
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceSize off = 0, range = 0;
    VkImageView view[7] = {};
    VkDescriptorType type[7] = {};
};
static std::map<uint64_t, FakeSet> g_set;
VkResult vkAllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo *ai, VkDescriptorSet *s)
{
    CHECK(ai->descriptorSetCount == 1 && ai->pSetLayouts == &g_f4.dsl[F4_PIPE_DF] && ai->descriptorPool == g_f4.dpool,
          "set allocation");
    if (g_sets++ == g_fail_set)
        return VK_ERROR_OUT_OF_POOL_MEMORY;
    *s = (VkDescriptorSet)(uintptr_t)(++g_next); /* sets go back with the pool: not in g_live */
    g_set[(uint64_t)(uintptr_t)*s] = FakeSet{};
    return VK_SUCCESS;
}
void vkUpdateDescriptorSets(VkDevice, uint32_t n, const VkWriteDescriptorSet *w, uint32_t, const VkCopyDescriptorSet *)
{
    for (uint32_t i = 0; i < n; ++i)
    {
        FakeSet &s = g_set[(uint64_t)(uintptr_t)w[i].dstSet];
        CHECK(w[i].dstBinding < 7 && w[i].descriptorCount == 1, "binding %u", w[i].dstBinding);
        s.type[w[i].dstBinding] = w[i].descriptorType;
        if (w[i].pBufferInfo)
            s.buf = w[i].pBufferInfo->buffer, s.off = w[i].pBufferInfo->offset, s.range = w[i].pBufferInfo->range;
        else
        {
            CHECK(w[i].pImageInfo->imageLayout == VK_IMAGE_LAYOUT_GENERAL, "layout");
            s.view[w[i].dstBinding] = w[i].pImageInfo->imageView;
        }
    }
}
static VkPipeline g_bound_pipe;
static VkDescriptorSet g_bound_set;
static uint32_t g_dx, g_dy, g_dz, g_dispatches;
void vkCmdBindPipeline(VkCommandBuffer, VkPipelineBindPoint bp, VkPipeline p)
{
    CHECK(bp == VK_PIPELINE_BIND_POINT_COMPUTE, "bind point");
    g_bound_pipe = p;
}
void vkCmdBindDescriptorSets(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout l, uint32_t first, uint32_t n,
                                    const VkDescriptorSet *s, uint32_t, const uint32_t *)
{
    CHECK(l == g_f4.pl[F4_PIPE_DF] && first == 0 && n == 1, "set bind");
    g_bound_set = *s;
}
void vkCmdDispatch(VkCommandBuffer, uint32_t x, uint32_t y, uint32_t z) { g_dx = x, g_dy = y, g_dz = z, g_dispatches++; }
static int g_flushes;
static size_t g_flush_min = SIZE_MAX; /* the smallest UBO flush (test_memory: the whole buffer, NIT 3) */
static void ps5vk_flush_cpu_cache(const void *, size_t n)
{
    g_flushes++;
    if (n >= HX_UBO_BYTES && n < g_flush_min)
        g_flush_min = n;
}
/* Model E's UBOs (hx_df_ubos_then_images): from the pool's room; g_fail_buf fails that one */
static int g_bufs = 0, g_fail_buf = -1;
static std::map<uint64_t, std::vector<uint8_t>> g_bufmem;
static bool f4_buffer(uint32_t bytes, VkBufferUsageFlags usage, VkBuffer *b, VmaAllocation *a, void **map,
                      const char *, bool inside_only = false)
{
    CHECK(usage == VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT && !inside_only, "UBO kind (as Model E's own)");
    if (g_bufs++ == g_fail_buf || !pool_take(((uint64_t)bytes + 65535u) / 65536u * 65536u))
    {
        *b = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *map = nullptr;
        return false;
    }
    *b = mk<VkBuffer>();
    *a = mk<VmaAllocation>();
    auto &m = g_bufmem[(uint64_t)(uintptr_t)*a];
    m.assign(bytes, 0xcd);
    *map = m.data();
    return true;
}
static void free_ubos() /* Model E's teardown (f4_variant_destroy) */
{
    for (uint32_t i = 0; i < F4_RING; ++i)
    {
        if (g_f4.ubo[i])
            gone((uint64_t)(uintptr_t)g_f4.ubo[i]), gone((uint64_t)(uintptr_t)g_f4.ubo_a[i]);
        g_bufmem.erase((uint64_t)(uintptr_t)g_f4.ubo_a[i]);
        g_f4.ubo[i] = VK_NULL_HANDLE, g_f4.ubo_a[i] = VK_NULL_HANDLE, g_f4.ubo_map[i] = nullptr;
    }
}
static std::set<std::string> g_sw;
static bool sw_on(const char *p) { return g_sw.count(p) != 0; }

#include "hx_df.inc"
#include "hx_df_glsl.h"

/* ---- helpers ---- */
static void set_pair(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh)
{
    memset(&hx_live.view, 0, sizeof(hx_live.view));
    hx_live.view.hdr.lw = lw, hx_live.view.hdr.lh = lh, hx_live.view.hdr.ow = ow, hx_live.view.hdr.oh = oh;
}
static void reset_counts() { g_images = g_maps = g_sets = 0; }
static void release_all()
{
    hx_df_release();
    CHECK(g_live.empty(), "handles left after release: %zu", g_live.size());
}
static void params_of(const uint8_t *u, float k[4], uint32_t w[4])
{
    memcpy(k, u, 16);
    memcpy(w, u + 16, 16);
}

static void test_pure()
{
    /* golden std140 values: vec4 (T, S, F, G), uvec4 (N, R, flags, Np), vec4 (Tp, A, Am, Q), uvec4 (B, 0, 0, 0), from the
     * shader's offline reference (its own rounding: to 1e-6) */
    struct Gold { int level; float scale; float f[8]; uint32_t u[4]; } gold[] = {
        {1, 4.f / 3.f, {.45f, .9f, 0, .9f, .45f, .2f, .8f, .4f}, {1, 14, 2, 14}},
        {1, 2, {.45f, .9f, 0, .92f, .47f, .2f, .76f, .44f}, {1, 14, 2, 13}},
        {1, 3, {.45f, .9f, 0, .95f, .5f, .2f, .7f, .5f}, {1, 14, 2, 12}},
        {2, 4.f / 3.f, {.5f, 1, 0, .9f, .5f, .15f, .7f, .5f}, {2, 13, 3, 8}},
        {2, 2, {.5f, 1, 0, .92f, .54f, .15f, .66f, .58f}, {2, 13, 3, 7}},
        {2, 3, {.5f, 1, 0, .95f, .6f, .15f, .6f, .7f}, {2, 13, 4, 5}},
        {3, 4.f / 3.f, {.6f, 1, .2f, .95f, .6f, .15f, .6f, .65f}, {2, 13, 5, 5}},
        {3, 2, {.6f, 1, .2f, .97f, .64f, .15f, .54f, .73f}, {2, 13, 6, 4}},
        {3, 3, {.6f, 1, .2f, 1, .7f, .15f, .45f, .85f}, {2, 13, 8, 3}},
        {3, 9, {.6f, 1, .2f, 1, .7f, .15f, .45f, .85f}, {2, 13, 8, 3}},     /* beyond 3x: 3x's */
        {3, NAN, {.6f, 1, .2f, .95f, .6f, .15f, .6f, .65f}, {2, 13, 5, 5}}, /* no ratio: the gentle row */
        {0, 3, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0}}};
    for (const Gold &g : gold)
        for (uint32_t r = 0; r < 2; ++r)
        {
            uint8_t b[HX_DF_PARAM_BYTES];
            memset(b, 0xee, sizeof(b));
            hx_df_params(g.level, r != 0, g.scale, b);
            float f[8];
            uint32_t u[8];
            memcpy(f, b, 16), memcpy(u, b + 16, 16), memcpy(f + 4, b + 32, 16), memcpy(u + 4, b + 48, 16);
            for (int i = 0; i < 8; ++i)
                CHECK(std::fabs(f[i] - g.f[i]) < 1e-6f, "level %d at %.2fx: float %d %g", g.level, (double)g.scale, i, (double)f[i]);
            CHECK(u[0] == g.u[0] && u[1] == g.u[1] && u[3] == g.u[2] && u[4] == g.u[3], "level %d at %.2fx: N R Np B %u %u %u %u",
                  g.level, (double)g.scale, u[0], u[1], u[3], u[4]);
            CHECK(u[2] == (r | (g.level ? 2u : 0u)) && !u[5] && !u[6] && !u[7], "level %d: flags %u, padding", g.level, u[2]);
        }
    /* each level catches at least what the one below does, and each at a bigger jump what it does at a smaller one */
    const auto more = [](const HxDfLevel &a, const HxDfLevel &b) {
        return b.T >= a.T && b.S >= a.S && b.F >= a.F && b.G >= a.G && b.Tp >= a.Tp && b.Am <= a.Am && b.Q >= a.Q && b.N >= a.N &&
               b.R <= a.R && b.Np >= a.Np && b.B <= a.B;
    };
    for (float sc : {4.f / 3.f, 2.f, 3.f})
        for (int l = 1; l < 3; ++l)
        {
            const HxDfLevel a = hx_df_at(l, sc), b = hx_df_at(l + 1, sc);
            CHECK(more(a, b) && b.Tp > a.Tp && b.Q > a.Q && b.B < a.B && b.Np > a.Np, "%s above %s at %.2fx", HX_DF_NAMES[l + 1],
                  HX_DF_NAMES[l], (double)sc);
        }
    for (int l = 1; l < 4; ++l)
        CHECK(more(hx_df_at(l, 4.f / 3.f), hx_df_at(l, 2)) && more(hx_df_at(l, 2), hx_df_at(l, 3)) && hx_df_at(l, 3).Q > hx_df_at(l, 2).Q &&
                  hx_df_at(l, 2).Q > hx_df_at(l, 4.f / 3.f).Q, "%s grows with the jump", HX_DF_NAMES[l]);
    uint8_t b0[HX_DF_PARAM_BYTES], b1[HX_DF_PARAM_BYTES];
    for (int bad : {-5, 9})
    {
        hx_df_params(bad, bad > 0, 3, b0), hx_df_params(0, bad > 0, 3, b1);
        CHECK(!memcmp(b0, b1, sizeof(b0)), "out-of-range level is OFF");
    }
    for (int m = 0; m < 8; ++m)
        CHECK(hx_df_level(m & 1, m & 2, m & 4) == ((m & 4) ? 3 : (m & 2) ? 2 : (m & 1) ? 1 : 0), "switch order %d", m);
    struct { uint32_t lw, lh, ow, oh; bool on; } pairs[] = {
        {1920, 1080, 2560, 1440, true}, {1280, 720, 2560, 1440, true}, {2560, 1440, 2560, 1440, false},
        {2560, 1440, 3840, 2160, false}, {1920, 1080, 3840, 2160, true}, {1280, 720, 3840, 2160, true},
        {1280, 720, 1280, 720, false}, {1920, 1080, 1920, 1080, false}, {1600, 900, 2560, 1440, false}};
    for (auto &p : pairs)
        CHECK(hx_df_pair(p.lw, p.lh, p.ow, p.oh) == p.on, "pair %ux%u -> %ux%u", p.lw, p.lh, p.ow, p.oh);
    /* the reservation holds the three images even with rows padded to 64 and 64 KiB alignment */
    for (auto wh : {std::pair<uint32_t, uint32_t>{1280, 720}, {1920, 1080}})
    {
        const uint64_t rows = (wh.second + 63u) / 64u * 64u;
        const uint64_t one = (wh.first * rows * 8u + 65535u) / 65536u * 65536u;
        CHECK(3u * one <= hx_df_bytes(wh.first, wh.second), "reservation %ux%u: %llu > %u", wh.first, wh.second,
              (unsigned long long)(3u * one), hx_df_bytes(wh.first, wh.second));
    }
    CHECK(hx_df_bytes(1280, 720) == 22118400u + (4u << 20) && hx_df_bytes(1920, 1080) == 49766400u + (4u << 20), "bytes");
    for (uint64_t origin = 0; origin < 64; ++origin)
        for (uint64_t seq = origin; seq < origin + 64; ++seq)
            CHECK(hx_df_parity((uint32_t)(seq % F4_RING), origin) == ((seq - origin) & 1u), "parity %llu %llu",
                  (unsigned long long)origin, (unsigned long long)seq);
    CHECK(HX_DF_UBO_OFF == 8192u && HX_DF_UBO_OFF % 256u == 0 && HX_DF_PARAM_BYTES <= HX_DF_UBO_BYTES, "UBO place");
}

static void init_fakes()
{
    g_f4.dev = (VkDevice)(uintptr_t)1;
    g_f4.va = (VmaAllocator)(uintptr_t)2;
    g_f4.dpool = (VkDescriptorPool)(uintptr_t)3;
    for (int i = 0; i < F4_KMAX + 4; ++i)
    {
        g_f4.dsl[i] = (VkDescriptorSetLayout)(uintptr_t)(100 + i);
        g_f4.pipe[i] = (VkPipeline)(uintptr_t)(200 + i);
        g_f4.pl[i] = (VkPipelineLayout)(uintptr_t)(300 + i);
    }
    for (uint32_t i = 0; i < F4_RING; ++i)
        g_f4.ubo[i] = (VkBuffer)(uintptr_t)(400 + i);
    for (int i = 0; i < 4; ++i)
        g_f4.dview[i] = (VkImageView)(uintptr_t)(500 + i);
}

static bool make(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh, uint64_t origin)
{
    set_pair(lw, lh, ow, oh);
    reset_counts();
    const bool img = hx_df_create(hx_live.view);
    hx_live.origin = origin;
    hx_df_setup(hx_live.view);
    memset(&hx_live.view, 0, sizeof(hx_live.view)); /* hx_byof_close_file: the pack is closed right after the load */
    CHECK(img || !hx_live.df_on, "no images, no pass");
    return hx_live.df_on;
}

static void test_create()
{
    init_fakes();
    hx_df_ready = true, hx_live.df_fits = true, hx_df_load_off = true;
    CHECK(!make(1280, 720, 2560, 1440, 0) && g_images == 0 && g_log.find("made without its room") != std::string::npos,
          "the pool made without the pass's room: nothing made, said");
    hx_df_load_off = false;
    hx_df_ready = false, hx_live.df_fits = true;
    CHECK(!make(1280, 720, 2560, 1440, 0) && g_images == 0, "no pipeline: nothing made");
    hx_df_ready = true, hx_live.df_fits = false;
    CHECK(!make(1280, 720, 2560, 1440, 0) && g_images == 0 && g_log.find("descriptor pool") != std::string::npos,
          "no room in the pool: nothing made, said");
    hx_live.df_fits = true;
    CHECK(!make(2560, 1440, 2560, 1440, 0) && g_images == 0, "native 1440p: bypassed");
    CHECK(!make(2560, 1440, 3840, 2160, 0) && g_images == 0, "1440p -> 4K: not a pair of the fix");
    for (int f = 0; f < 3; ++f)
    {
        g_fail_image = f;
        CHECK(!make(1280, 720, 3840, 2160, 0), "image %d fails: no pass", f);
        CHECK(g_live.empty(), "image %d fails: leaks %zu", f, g_live.size());
        CHECK(!hx_live.df_view[0] && !hx_live.df_image[2], "image %d fails: cleared", f);
    }
    g_fail_image = -1;
    for (int f = 0; f < 3; ++f)
    {
        g_fail_map = f;
        CHECK(!make(1920, 1080, 2560, 1440, 0) && g_live.empty(), "map %d fails: no pass, no leak", f);
    }
    g_fail_map = -1;
    for (int f = 0; f < (int)F4_RING; ++f)
    {
        g_fail_set = f;
        CHECK(!make(1920, 1080, 3840, 2160, 3), "set %d fails: no pass", f);
        CHECK(g_live.empty() && !hx_live.df_view[0], "set %d fails: images released", f);
        for (uint32_t i = 0; i < F4_RING; ++i)
            CHECK(!hx_live.df_sets[i], "set %d fails: sets cleared", f);
    }
    g_fail_set = -1;
    CHECK(g_inside_seen, "every image inside the reserved block only (inside_only)");
    /* success: 3 images zeroed, 8 sets with the right views */
    for (uint32_t lw : {1280u, 1920u})
        for (uint64_t origin : {0ull, 1ull, 6ull, 13ull})
        {
            const uint32_t lh = lw == 1280u ? 720u : 1080u;
            CHECK(make(lw, lh, 3840, 2160, origin), "made %u origin %llu", lw, (unsigned long long)origin);
            CHECK(hx_live.df_gx == lw / 8u && hx_live.df_gy == (lh + 7u) / 8u && hx_live.df_scale == 3840.f / (float)lw,
                  "the grid %ux%u and the ratio %.2f outlive the pack's view", hx_live.df_gx, hx_live.df_gy, (double)hx_live.df_scale);
            CHECK(g_live.size() == 9 && g_images == 3 && g_sets == (int)F4_RING, "3 images (+allocs, views), 8 sets");
            for (int i = 0; i < 3; ++i)
            {
                const auto &m = g_mem[(uint64_t)(uintptr_t)hx_live.df_alloc[i]];
                bool zero = true;
                for (uint8_t v : m) zero = zero && v == 0;
                CHECK(zero, "image %d zeroed", i);
            }
            for (uint32_t i = 0; i < F4_RING; ++i)
            {
                const FakeSet &s = g_set[(uint64_t)(uintptr_t)hx_live.df_sets[i]];
                const uint32_t par = (uint32_t)((i + 8u * 100u - origin) & 1u);
                CHECK(s.buf == g_f4.ubo[i] && s.off == 8192u && s.range == 64u, "slot %u: UBO", i);
                CHECK(s.type[0] == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && s.type[1] == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE &&
                          s.type[2] == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE && s.type[3] == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE &&
                          s.type[4] == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE && s.type[5] == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE &&
                          s.type[6] == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                      "slot %u: kinds", i);
                CHECK(s.view[1] == g_f4.dview[2] && s.view[2] == g_f4.dview[0] && s.view[4] == hx_live.df_view[0],
                      "slot %u: colour, motion, output", i);
                CHECK(s.view[6] == g_f4.dview[1], "slot %u: the game's depth", i);
                CHECK(s.view[3] == hx_live.df_view[1 + (par ^ 1u)] && s.view[5] == hx_live.df_view[1 + par],
                      "slot %u: histories by parity", i);
            }
            release_all();
            CHECK(!hx_live.df_on && !hx_live.df_view[0] && !hx_live.df_gx && hx_live.df_scale == 0, "released");
            hx_df_release(); /* twice */
            CHECK(g_live.empty(), "twice: nothing");
        }
}

/* ---- MUST-FIX 1: the optional pass never refuses Model E ----
 * f4_pool_ensure's rule (fsr4_f4.inc f4_pool_ensure_need), modelled: an existing pool is reused when it holds the need
 * and is not 24 MiB too big, else released (its memory back); then the largest free block must hold the need, the free
 * total the need + the 80 MiB headroom guard; then the pool is created (or not). hx_df_pool_ensure drives it as
 * f4_pool_ensure_e does; hx_df_ubos_then_images then makes the UBOs and the images inside the pool's room */
struct FakeDev
{
    uint64_t big, sum;      /* the device's largest free block and free total */
    bool pool = false;
    uint64_t pool_bytes = 0;
    int fail_create = -1;   /* the ensure call (0-based) whose pool creation fails */
    int calls = 0;
    std::vector<uint64_t> asked;
    bool ensure(uint64_t need)
    {
        const int call = calls++;
        asked.push_back(need);
        const uint64_t guard = 80ull << 20;
        if (pool)
        {
            if (pool_bytes >= need && pool_bytes <= need + (24ull << 20))
                return true;
            sum += pool_bytes, big = std::max(big, pool_bytes), pool = false, pool_bytes = 0;
        }
        if (big < need || sum < need + guard)
            return false;
        if (call == fail_create)
            return false;
        pool = true, pool_bytes = need, sum -= need;
        return true;
    }
};
static uint64_t base_need(uint32_t lw, uint32_t ow) /* a Model E pool (any size will do; these are near the logs') */
{
    return (lw == 1280u ? 152ull : 236ull) * 1048576ull + (ow == 3840u ? 64ull << 20 : 0);
}
/* one Model E load's memory: the pool, then (resources) Model E's own allocations, then the UBOs and the pass's
 * images. Returns whether Model E loads; *df whether the pass is on */
static bool load_e(FakeDev &d, uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh, bool *df, int fail_buf = -1,
                   uint64_t e_own_extra = 0)
{
    const uint64_t base = base_need(lw, ow), extra = hx_df_pool_extra(lw, lh, ow, oh);
    *df = false;
    const bool pool = hx_df_pool_ensure(hx_df_ready, base, extra, d.pool, d.pool_bytes,
                                        [&d](uint64_t n) { return d.ensure(n); });
    if (!pool)
        return false;
    /* Model E's own allocations: all of its need but the margin and 2 MiB for its UBOs (plus a test's overrun) */
    const uint64_t e_own = base - (16ull << 20) - (2ull << 20) + e_own_extra;
    g_pool_left = (int64_t)d.pool_bytes - (int64_t)e_own;
    if (g_pool_left < 0)
        return false;
    set_pair(lw, lh, ow, oh);
    hx_live.df_fits = true;
    reset_counts();
    g_bufs = 0, g_fail_buf = fail_buf, g_flush_min = SIZE_MAX;
    const bool ok = hx_df_ubos_then_images(hx_live.view);
    g_fail_buf = -1;
    if (ok)
    {
        hx_live.origin = 5;
        hx_df_setup(hx_live.view);
        *df = hx_live.df_on;
        CHECK(g_flush_min >= (size_t)(*df || !hx_df_load_off ? HX_DF_UBO_OFF + HX_DF_UBO_BYTES : HX_UBO_BYTES),
              "every UBO zeroed and flushed whole (%zu)", g_flush_min);
        for (uint32_t i = 0; i < F4_RING; ++i)
        {
            const auto &m = g_bufmem[(uint64_t)(uintptr_t)g_f4.ubo_a[i]];
            bool zero = !m.empty();
            for (uint8_t b : m) zero = zero && b == 0;
            CHECK(zero, "UBO %u zeroed whole (%zu bytes)", i, m.size());
        }
    }
    return ok;
}
static void end_load()
{
    hx_df_release();
    free_ubos();
    g_pool_left = -1;
    CHECK(g_live.empty(), "leaks after a load: %zu", g_live.size());
}
static void test_memory()
{
    init_fakes();
    for (uint32_t i = 0; i < F4_RING; ++i)
        g_f4.ubo[i] = VK_NULL_HANDLE;
    hx_df_ready = true;
    const uint64_t MiB = 1048576ull, guard = 80ull << 20;
    struct { uint32_t lw, lh, ow, oh; } pairs[] = {{1280, 720, 2560, 1440}, {1280, 720, 3840, 2160},
                                                   {1920, 1080, 2560, 1440}, {1920, 1080, 3840, 2160}};
    int cases = 0;
    for (auto &p : pairs)
    {
        const uint64_t base = base_need(p.lw, p.ow), extra = hx_df_pool_extra(p.lw, p.lh, p.ow, p.oh);
        CHECK(extra == (p.lw == 1280u ? 26u : 52u) * MiB, "the pass's room %ux%u: %.1f MiB", p.lw, p.lh,
              (double)extra / MiB);
        CHECK(extra >= 3u * img_bytes(p.lw, p.lh), "the room holds the three images");
        bool df = false;
        /* plenty: Model E with the pass, one request */
        {
            FakeDev d{4096 * MiB, 4096 * MiB};
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && df, "%u: plenty - Model E with the pass", p.lw);
            CHECK(d.asked.size() == 1 && d.asked[0] == base + extra && !hx_df_load_off, "%u: one request, with it", p.lw);
            end_load(), cases++;
        }
        /* the largest block holds Model E but not Model E + the pass */
        for (uint64_t big : {base, base + extra - 1, base + extra / 2})
        {
            FakeDev d{big, 4096 * MiB};
            g_log.clear();
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && !df, "%u: largest block %.1f MiB - Model E alone", p.lw,
                  (double)big / MiB);
            CHECK(d.asked.size() == 2 && d.asked[0] == base + extra && d.asked[1] == base,
                  "%u: largest block - then Model E's own request, unchanged", p.lw);
            CHECK(hx_df_load_off && g_images == 0 && g_log.find("refused") != std::string::npos, "%u: no image, said",
                  p.lw);
            end_load(), cases++;
        }
        /* the 80 MiB headroom guard holds Model E but not Model E + the pass */
        for (uint64_t sum : {base + guard, base + guard + extra - 1})
        {
            FakeDev d{4096 * MiB, sum};
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && !df, "%u: guard %.1f MiB free - Model E alone", p.lw,
                  (double)sum / MiB);
            CHECK(d.asked.size() == 2 && d.asked[1] == base && d.sum == sum - base, "%u: guard - Model E's own pool",
                  p.lw);
            end_load(), cases++;
        }
        /* below Model E's own need: refused as without the pass (the guard kept intact: never relaxed for it) */
        {
            FakeDev d{4096 * MiB, base + guard - 1};
            CHECK(!load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && d.asked.back() == base && !d.pool,
                  "%u: no room for Model E - refused, as without the pass", p.lw);
            end_load(), cases++;
        }
        /* the pool's creation fails with the pass's room: Model E's own is made */
        {
            FakeDev d{4096 * MiB, 4096 * MiB};
            d.fail_create = 0;
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && !df && d.asked.size() == 2 && d.pool_bytes == base,
                  "%u: pool creation fails - Model E alone", p.lw);
            end_load(), cases++;
        }
        /* an existing pool that holds Model E only: kept, no release for the pass */
        {
            FakeDev d{base + extra - 1, 4096 * MiB};
            d.pool = true, d.pool_bytes = base;
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && !df && d.asked.size() == 1 && d.asked[0] == base &&
                      d.pool_bytes == base,
                  "%u: Model E's pool kept as it is", p.lw);
            end_load(), cases++;
        }
        /* a pool from the load before with the pass's room: reused for both */
        {
            FakeDev d{0, 4096 * MiB};
            d.pool = true, d.pool_bytes = base + extra;
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && df && d.asked.size() == 1, "%u: pool reused, pass on",
                  p.lw);
            end_load(), cases++;
        }
        /* late: Model E's own allocations took more than planned - the UBOs still come first, the images find no
         * room, Model E loads without the pass */
        for (uint64_t over : {extra - 4 * MiB, extra, extra + MiB})
        {
            FakeDev d{4096 * MiB, 4096 * MiB};
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df, -1, over) && !df, "%u: overrun %.1f MiB - Model E alone",
                  p.lw, (double)over / MiB);
            CHECK(g_bufs == (int)F4_RING, "%u: every UBO made before the images", p.lw);
            end_load(), cases++;
        }
        /* a UBO fails: Model E's own failure, as without the pass - and no image of the pass was made by then */
        for (int f = 0; f < (int)F4_RING; ++f)
        {
            FakeDev d{4096 * MiB, 4096 * MiB};
            CHECK(!load_e(d, p.lw, p.lh, p.ow, p.oh, &df, f), "%u: UBO %d fails - Model E's failure", p.lw, f);
            CHECK(g_images == 0 && !hx_live.df_view[0], "%u: UBO %d fails - no image of the pass made", p.lw, f);
            end_load(), cases++;
        }
        /* the same failure without the pass (no pipeline): the same outcome */
        hx_df_ready = false;
        {
            FakeDev d{4096 * MiB, 4096 * MiB};
            CHECK(load_e(d, p.lw, p.lh, p.ow, p.oh, &df) && !df && d.asked.size() == 1 && d.asked[0] == base,
                  "%u: no pipeline - Model E's own request only", p.lw);
            end_load(), cases++;
        }
        hx_df_ready = true;
    }
    /* native 1440p and 1440p -> 4K: no room asked, ever */
    for (uint32_t ow : {2560u, 3840u})
    {
        const uint32_t oh = ow == 2560u ? 1440u : 2160u;
        CHECK(hx_df_pool_extra(2560, 1440, ow, oh) == 0, "1440p input: no room");
        FakeDev d{4096 * MiB, 4096 * MiB};
        bool df = true;
        CHECK(load_e(d, 2560, 1440, ow, oh, &df) && !df && d.asked.size() == 1, "1440p input: one request");
        end_load(), cases++;
    }
    hx_df_load_off = false;
    printf("memory: %d Model E loads (720p / 1080p): largest block, guard, pool creation, late overrun and UBO "
           "failures - Model E always as without the pass, 0 leaks\n", cases);
}

/* the frame worker records ahead, the render thread inserts in order, some blocks are dropped; HelixSR's reset as
 * f4_apply works it out (a gap or a chain's phase 0) */
static void test_fuzz()
{
    std::mt19937_64 rng(20261229);
    uint64_t blocks = 0, restarts = 0, continued = 0, offs = 0, toggles = 0;
    for (int chain = 0; chain < 40; ++chain)
    {
        const bool p1080 = rng() & 1;
        const uint64_t origin = rng() % 1000;
        const bool uhd = rng() & 1;
        const uint32_t lw = p1080 ? 1920 : 1280, lh = p1080 ? 1080 : 720, ow = uhd ? 3840 : 2560;
        CHECK(make(lw, lh, ow, uhd ? 2160 : 1440, origin),
              "fuzz chain %d", chain);
        alignas(16) static uint8_t ubo[F4_RING][HX_DF_UBO_OFF + HX_DF_UBO_BYTES];
        uint64_t prev_inserted = 0;
        bool have_prev = false;
        VkImageView last_written = VK_NULL_HANDLE; /* by the last block the GPU ran with the pass on */
        int prev_level = -1;
        for (int n = 0; n < 1500; ++n)
        {
            const uint64_t seq = origin + (uint64_t)n;
            if (rng() % 97 == 0) /* the menu */
            {
                g_sw.clear();
                const int pick = (int)(rng() % 4);
                static const char *const sw[4] = {nullptr, HX_DF_FLAG_LOW, HX_DF_FLAG_MED, HX_DF_FLAG_HIGH};
                if (pick) g_sw.insert(sw[pick]);
                if (rng() % 5 == 0) g_sw.insert(HX_DF_FLAG_LOW); /* a stray lower switch: the highest wins */
                hx_df_poll();
                toggles++;
            }
            const uint32_t i = (uint32_t)(seq % F4_RING);
            f4_slot s = {};
            g_dispatches = 0;
            CHECK(hx_df_record((VkCommandBuffer)(uintptr_t)9, i, s) == 1 && s.hx_df && g_dispatches == 1, "recorded");
            CHECK(g_bound_pipe == g_f4.pipe[F4_PIPE_DF] && g_bound_set == hx_live.df_sets[i], "bound");
            CHECK(g_dx == (lw + 7u) / 8u && g_dy == (lh + 7u) / 8u && g_dz == 1, "grid");
            if (rng() % 23 == 0) /* not inserted (no room, other images): the next one has a gap */
                continue;
            const bool gap = !have_prev || prev_inserted + 1 != seq;
            const bool hx_reset = gap || seq == origin;
            memset(ubo[i], 0x5a, sizeof(ubo[i]));
            hx_df_patch(ubo[i], hx_reset);
            bool guard = true;
            for (uint32_t b = 0; b < HX_DF_UBO_OFF; ++b) guard = guard && ubo[i][b] == 0x5a;
            for (uint32_t b = HX_DF_UBO_OFF + HX_DF_PARAM_BYTES; b < sizeof(ubo[i]); ++b) guard = guard && ubo[i][b] == 0x5a;
            CHECK(guard, "the patch writes its 64 bytes only (HelixSR's UBO and reset word untouched)");
            float k[4];
            uint32_t w[4];
            params_of(ubo[i] + HX_DF_UBO_OFF, k, w);
            const int level = __atomic_load_n(&hx_df_mode, __ATOMIC_ACQUIRE);
            const bool on = (w[2] & 2u) != 0, restart = (w[2] & 1u) != 0;
            uint8_t want[HX_DF_PARAM_BYTES];
            hx_df_params(level, restart, (float)ow / (float)lw, want);
            CHECK(on == (level > 0) && !memcmp(want, ubo[i] + HX_DF_UBO_OFF, sizeof(want)), "the level's parameters at this pair's ratio");
            CHECK(!hx_reset || restart, "HelixSR's reset restarts the pass");
            CHECK(!(prev_level == 0 && !restart) || !on, "on after OFF restarts the pass");
            if (on && !restart)
            {
                /* it reads the history the GPU wrote last: the block just before, with the pass on */
                const FakeSet &st = g_set[(uint64_t)(uintptr_t)hx_live.df_sets[i]];
                CHECK(last_written != VK_NULL_HANDLE && st.view[3] == last_written,
                      "seq %llu reads the history the block before wrote", (unsigned long long)seq);
                continued++;
            }
            restarts += on && restart;
            offs += !on;
            const FakeSet &st = g_set[(uint64_t)(uintptr_t)hx_live.df_sets[i]];
            last_written = on ? st.view[5] : VK_NULL_HANDLE; /* OFF: a copy, no history written */
            prev_level = level;
            prev_inserted = seq, have_prev = true;
            blocks++;
        }
        release_all();
    }
    printf("fuzz: %llu blocks inserted, %llu continued the history, %llu restarted it, %llu OFF copies, %llu toggles\n",
           (unsigned long long)blocks, (unsigned long long)continued, (unsigned long long)restarts,
           (unsigned long long)offs, (unsigned long long)toggles);
    CHECK(blocks > 50000 && continued > 20000 && restarts > 1000 && offs > 5000, "fuzz coverage");
}

/* ---- the shader, run on the host from its own source ---- */
namespace sh = hxglsl;
struct Pass /* the pass over a sequence, its history kept as the ring keeps it */
{
    int level;
    float scale;
    int n = 0;
    long lifted = 0; /* in the last frame */
    long hist_reads = 0; /* its history texels read (the images change places after it) */
    static constexpr int W = 48, H = 32;
    sh::texture2D out;
    Pass(int l, float s) : level(l), scale(s)
    {
        sh::colour.size(W, H, {1, 1, 1, 0.5f}), sh::motion.size(W, H), sh::previous.size(W, H);
        sh::depth.size(W, H);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                sh::depth.at(x, y).x = 0.01f + 1e-4f * (float)y + 2e-5f * (float)x; /* ground seen at a slant: affine */
    }
    static void ground(float v = 1.0f)
    {
        v = sh::half(v); /* the game's colour is RGBA16F too */
        for (auto &t : sh::colour.t) t = {v, v, v, 0.5f};
    }
    static void dark(int x0, int y0, int w, int h, float v = 0.1f)
    {
        v = sh::half(v);
        for (int y = y0; y < y0 + h; ++y)
            for (int x = x0; x < x0 + w; ++x) sh::colour.at(x, y) = {v, v, v, 0.5f};
    }
    void run()
    {
        uint8_t par[HX_DF_PARAM_BYTES];
        hx_df_params(level, n == 0, scale, par);
        sh::frame(par);
        out = sh::filtered;
        lifted = 0;
        for (size_t i = 0; i < out.t.size(); ++i)
        {
            const bool same = !memcmp(&out.t[i], &sh::colour.t[i], sizeof(sh::vec4));
            lifted += !same;
            CHECK(!memcmp(&out.t[i].w, &sh::colour.t[i].w, 4), "alpha bit for bit");
        }
        CHECK(!sh::colour.outside && !sh::motion.outside && !sh::previous.outside && !sh::depth.outside && !sh::filtered.outside &&
                  !sh::history.outside, "no fetch or store outside the images");
        hist_reads = sh::previous.reads;
        if (level) sh::previous = sh::history;
        n++;
    }
    void warm(int frames = 12) { ground(); for (int i = 0; i < frames; ++i) run(); }
};
static void test_shader()
{
    /* OFF: a copy bit for bit (NaN, infinities), no history written */
    {
        Pass p(0, 3);
        sh::colour.at(3, 3) = {NAN, 1, INFINITY, 0.25f};
        Pass::dark(10, 10, 1, 1);
        p.run();
        CHECK(!p.lifted, "OFF copies");
        for (auto &t : sh::history.t) CHECK(!t.x && !t.w, "OFF writes no history");
    }
    /* a dark streak (24 texels long, 1 to 4 rows) for one frame: how many of its rows each level lifts on flat ground, at 2x
     * and 3x. Where the depth is not flat every level has v1's rule: 2 rows, the middle one of 3, none of 4 */
    static const int takes[2][4][4] = {{{0, 0, 0, 0}, {1, 2, 1, 0}, {1, 2, 3, 2}, {1, 2, 3, 4}},
                                       {{0, 0, 0, 0}, {1, 2, 1, 0}, {1, 2, 3, 4}, {1, 2, 3, 4}}};
    static const int v1[4] = {1, 2, 1, 0};
    for (int s = 0; s < 2; ++s)
        for (int l = 1; l < 4; ++l)
            for (int rows = 1; rows <= 4; ++rows)
                for (int flat = 0; flat < 2; ++flat)
                {
                    Pass p(l, s ? 3.f : 2.f);
                    if (!flat)
                        for (int i = 0; i < Pass::W * Pass::H; ++i) sh::depth.t[(size_t)i].x *= (i * 7 % 5) < 2 ? 1.004f : 1.0f;
                    p.warm();
                    CHECK(!p.lifted, "clean ground is left alone");
                    Pass::dark(12, 14, 24, rows);
                    p.run();
                    long mid = 0; /* the streak's middle: not its ends, where more is lit */
                    for (int y = 14; y < 14 + rows; ++y)
                        for (int x = 16; x < 32; ++x) mid += p.out.at(x, y).x > 0.5f;
                    CHECK(mid == 16 * (flat ? takes[s][l][rows - 1] : v1[rows - 1]), "%s at %s, %d rows, flat %d: %ld lifted",
                          HX_DF_NAMES[l], s ? "3x" : "2x", rows, flat, mid);
                }
    for (int l = 1; l < 4; ++l)
        for (float sc : {4.f / 3.f, 2.f, 3.f})
        {
            const HxDfLevel L = hx_df_at(l, sc);
            /* the light goes out: nothing is lifted, then or later */
            {
                Pass p(l, sc);
                p.warm();
                Pass::ground(0.1f);
                for (int i = 0; i < 20; ++i)
                {
                    p.run();
                    CHECK(!p.lifted, "%s: light off, frame %d: %ld lifted", HX_DF_NAMES[l], i, p.lifted);
                }
            }
            /* a thin pole nearer than the ground, bright and dark by turns: never touched */
            {
                Pass p(l, sc);
                for (int y = 0; y < Pass::H; ++y) sh::depth.at(20, y).x *= 1.5f;
                for (int i = 0; i < 24; ++i)
                {
                    Pass::ground();
                    if (i & 1) Pass::dark(20, 0, 1, Pass::H);
                    p.run();
                    CHECK(!p.lifted, "%s: the pole, frame %d: %ld lifted", HX_DF_NAMES[l], i, p.lifted);
                }
            }
            /* paint that is always dark: never touched */
            {
                Pass p(l, sc);
                Pass::ground(), Pass::dark(8, 12, 30, 1), Pass::dark(20, 20, 2, 2);
                for (int i = 0; i < 24; ++i)
                {
                    p.run();
                    CHECK(!p.lifted, "%s: paint", HX_DF_NAMES[l]);
                }
            }
            /* the edge of a painted line, dark on every other frame as the jitter moves over it: it stays as drawn */
            {
                Pass p(l, sc);
                for (int i = 0; i < 24; ++i)
                {
                    Pass::ground(), Pass::dark(20, 0, 1 + (i & 1), Pass::H);
                    p.run();
                    CHECK(!p.lifted, "%s: the line's edge, frame %d: %ld lifted", HX_DF_NAMES[l], i, p.lifted);
                }
            }
            /* a dark spot that stays: lifted Np frames, then accepted for good; bright for one frame, it is a hole again */
            {
                Pass p(l, sc);
                p.warm(20);
                const float bright = sh::previous.at(20, 16).x;
                CHECK(std::fabs(bright - 1) < 1e-3f, "the mean of a bright texel");
                int lifts = 0, last = -1;
                for (int i = 0; i < 40; ++i)
                {
                    Pass::ground(), Pass::dark(20, 16, 1, 1), p.run();
                    if (p.lifted) lifts++, last = i;
                }
                CHECK(lifts == (int)L.Np && last == lifts - 1, "%s at %.2fx: a spot that stays: %d lifts, the last on frame %d (Np %u)",
                      HX_DF_NAMES[l], (double)sc, lifts, last, L.Np);
                CHECK(sh::previous.at(20, 16).x < 0.12f, "the mean has followed it: %g", (double)sh::previous.at(20, 16).x);
                Pass::ground();
                for (int i = 0; i < 12; ++i) p.run();
                CHECK(sh::floor(sh::previous.at(20, 16).w) == 0, "bright again: no strikes");
                Pass::dark(20, 16, 1, 1), p.run();
                CHECK(p.lifted == 1, "%s: a hole again", HX_DF_NAMES[l]);
            }
            /* the history is not poisoned: a hole of one frame, lifted or not, moves the mean by A of its depth only */
            {
                Pass p(l, sc);
                p.warm(20);
                Pass::dark(20, 16, 1, 1), p.run();
                const float m = sh::previous.at(20, 16).x;
                CHECK(p.lifted == 1 && std::fabs(m - (1 - L.A * 0.9f)) < 2e-3f, "%s: the mean after a hole %g", HX_DF_NAMES[l], (double)m);
                CHECK(std::fabs(p.out.at(20, 16).x - (0.1f + L.S * (L.G - 0.1f))) < 2e-3f, "%s: lifted to %g", HX_DF_NAMES[l],
                      (double)p.out.at(20, 16).x);
            }
        }
    /* the first frames weigh the same: a hole in the second one is 1/4 of the mean of 4 */
    for (int l = 1; l < 4; ++l)
    {
        Pass p(l, 3);
        p.warm(1), Pass::dark(20, 16, 1, 1), p.run();
        for (int i = 0; i < 2; ++i) Pass::ground(), p.run();
        const float m = sh::previous.at(20, 16).x;
        CHECK(std::fabs(m - (1 - 0.9f / 4)) < 2e-3f, "%s: the mean of the first 4 frames %g", HX_DF_NAMES[l], (double)m);
    }
    /* a hole that comes back 2 frames of every 5: every one goes, for good (v1 took its accepted hole as the history) */
    for (int l = 2; l < 4; ++l)
    {
        Pass p(l, 3);
        p.warm();
        int left = 0;
        for (int i = 0; i < 100; ++i)
        {
            Pass::ground();
            if (i % 5 < 2) Pass::dark(20, 16, 1, 1);
            p.run();
            left += i % 5 < 2 && p.out.at(20, 16).x < 0.3f;
        }
        CHECK(!left, "%s: a recurring hole left %d times", HX_DF_NAMES[l], left);
    }
    /* noise in streaks over a fifth of the ground: each level, and each bigger jump, leaves less; NaN, Inf, bad vectors and
     * bad depth change nothing and never spread */
    long left[4][2] = {};
    for (int s = 0; s < 2; ++s)
        for (int l = 0; l < 4; ++l)
        {
            std::mt19937 rng(7);
            Pass p(l, s ? 3.f : 2.f);
            for (int f = 0; f < 40; ++f)
            {
                Pass::ground();
                for (int k = 0; k < 24; ++k)
                    Pass::dark((int)(rng() % 40), (int)(rng() % 30), 2 + (int)(rng() % 7), 1 + (int)(rng() % 3));
                sh::colour.at(5, 6) = {NAN, 1, 1, 0.5f}, sh::colour.at(40, 9) = {1, INFINITY, 1, 0.5f};
                sh::motion.at(9, 20) = {NAN, 0, 0, 0}, sh::motion.at(30, 20) = {1e6f, 0, 0, 0};
                sh::depth.at(11, 25).x = NAN, sh::depth.at(33, 5).x = 0;
                p.run();
                CHECK(std::isnan(p.out.at(5, 6).x) && std::isinf(p.out.at(40, 9).y), "NaN and Inf pass through");
                int nf = 0;
                for (auto &t : p.out.t) nf += !std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z);
                for (auto &t : sh::previous.t) nf += 1000 * (!std::isfinite(t.x) || !std::isfinite(t.w));
                CHECK(nf == 2, "they do not spread, never into the history (%d)", nf);
                if (f >= 12)
                    for (int y = 2; y < Pass::H - 2; ++y)
                        for (int x = 2; x < Pass::W - 2; ++x) left[l][s] += p.out.at(x, y).x < 0.3f;
            }
        }
    CHECK(left[1][0] < left[0][0] && left[2][0] < left[1][0] && left[3][0] < left[2][0] && left[1][1] < left[0][1] &&
              left[2][1] < left[1][1] && left[3][1] < left[2][1], "each level leaves less");
    CHECK(left[1][1] <= left[1][0] && left[2][1] < left[2][0] && left[3][1] < left[3][0], "a 3x jump leaves less than 2x");
    printf("shader (its own source on the host): dark texels left in streaky noise, OFF / LOW / MED / HIGH: 2x %ld / %ld / %ld / %ld, "
           "3x %ld / %ld / %ld / %ld\n", left[0][0], left[1][0], left[2][0], left[3][0], left[0][1], left[1][1], left[2][1], left[3][1]);
}

/* v2.1: what a texel reads, and what the cheaper reads must not change */
static void test_shader_v21()
{
    const long px = (long)Pass::W * Pass::H;
    const long in = px - Pass::H; /* the last column looks a thousandth of a texel outside: no history there */
    const auto zero = [] { sh::colour.reads = sh::motion.reads = sh::depth.reads = 0; };
    for (int l = 1; l < 4; ++l)
        for (int moving = 0; moving < 2; ++moving)
        {
            Pass p(l, 2);
            for (auto &t : sh::motion.t) t = {moving ? 0.4f : 0.001f, moving ? 0.3f : 0.0f, 0, 0};
            p.warm();
            zero(), p.run();
            CHECK(sh::colour.reads == px && sh::motion.reads == px, "a bright texel: 1 colour, 1 motion");
            CHECK(moving ? p.hist_reads > 3 * px && p.hist_reads <= 4 * px : p.hist_reads == in,
                  "%s history taps, moving %d: %ld for %ld texels", HX_DF_NAMES[l], moving, p.hist_reads, px);
            CHECK(l == 3 || !sh::depth.reads, "no depth where nothing is dark");
            if (moving) continue;
            /* one dark texel: the 9 depths, 8 + 8 colours, 8 histories at the most (v2: 9 depths a texel, 24, 24) */
            Pass::dark(20, 16, 1, 1), zero(), p.run();
            CHECK(p.lifted == 1 && sh::depth.reads == 9 + (l == 3 ? 9 * Pass::H : 0) && sh::colour.reads <= px + 16 && p.hist_reads == in + 8,
                  "%s: a hole reads %ld depths, %ld colours, %ld histories", HX_DF_NAMES[l], sh::depth.reads,
                  sh::colour.reads - px, p.hist_reads - in);
        }
    /* poles at every slant, 1 to 3 texels thick, dark and bright by turns: never lifted. The 5 depths on the axes alone
     * lift those 2 to 3 thick: the diagonals of the depth test stay */
    for (int l = 1; l < 4; ++l)
        for (float th : {1.0f, 1.5f, 2.0f, 2.5f, 3.0f})
            for (int deg = 0; deg < 180; deg += 15)
            {
                Pass p(l, 3);
                const float ink = sh::half(0.1f);
                const float a = (float)deg * 3.14159265f / 180.0f;
                std::vector<uint8_t> pole((size_t)px);
                for (int y = 0; y < Pass::H; ++y)
                    for (int x = 0; x < Pass::W; ++x)
                        if (std::fabs(((float)x - 23.7f) * std::sin(a) - ((float)y - 15.6f) * std::cos(a)) < th / 2)
                            pole[(size_t)(y * Pass::W + x)] = 1, sh::depth.at(x, y).x *= 1.9f;
                long lifts = 0;
                for (int i = 0; i < 16; ++i)
                {
                    Pass::ground();
                    for (size_t k = 0; i & 1 && k < pole.size(); ++k)
                        if (pole[k]) sh::colour.t[k] = {ink, ink, ink, 0.5f};
                    p.run();
                    for (size_t k = 0; k < pole.size(); ++k) lifts += pole[k] && memcmp(&p.out.t[k], &sh::colour.t[k], 16);
                }
                CHECK(!lifts, "%s: a pole %g thick at %d degrees: %ld lifted", HX_DF_NAMES[l], (double)th, deg, lifts);
            }
    /* off the planes an accepted dark texel (MED: after 2 lifts) ends the mean (frames 0): the next frame is the history, whole */
    {
        Pass p(2, 2);
        for (int i = 0; i < Pass::W * Pass::H; ++i) sh::depth.t[(size_t)i].x *= (i * 7 % 5) < 2 ? 1.004f : 1.0f;
        p.warm(20);
        for (int i = 0; i < 3; ++i) Pass::ground(), Pass::dark(20, 16, 1, 1), p.run();
        CHECK(!p.lifted && std::fabs(sh::previous.at(20, 16).x - 0.1f) < 1e-3f, "accepted as dark");
        Pass::ground(), p.run();
        CHECK(sh::previous.at(20, 16).x == 1.0f, "bright again at once: %g", (double)sh::previous.at(20, 16).x);
        Pass::dark(20, 16, 1, 1), p.run();
        CHECK(p.lifted == 1, "and a hole again");
    }
    printf("v2.1 reads: 3 a texel standing still, 6 moving, 9 depths only where it is dark; poles 1 to 3 thick, 12 slants: none lifted\n");
}

/* the real SPIR-V: its interface */
static void test_spirv()
{
    const uint32_t *w = hx_df_spv;
    const size_t n = sizeof(hx_df_spv) / 4u;
    CHECK(n > 5 && w[0] == HX_SPV_MAGIC && w[1] <= 0x00010300u, "SPIR-V header, version %x (Vulkan 1.1: <= 1.3)", w[1]);
    CHECK(w[2] == 0x4832u, "the Wave32 generator tag (hx_w32_guard counts on it): %x", w[2]);
    std::map<uint32_t, uint32_t> binding, set, var_type, ptr_type, image_sampled, image_format, storage_class;
    std::set<uint32_t> caps, blocks;
    bool local = false;
    for (size_t i = 5; i < n;)
    {
        const uint32_t op = w[i] & 0xffffu, len = w[i] >> 16;
        if (!len || i + len > n) { CHECK(false, "bad instruction at %zu", i); break; }
        const uint32_t *a = w + i + 1;
        switch (op)
        {
        case 17: caps.insert(a[0]); break;                                                    /* OpCapability */
        case 16: if (a[1] == 17) local = a[2] == 8 && a[3] == 8 && a[4] == 1; break;          /* OpExecutionMode */
        case 71:                                                                              /* OpDecorate */
            if (a[1] == 33) binding[a[0]] = a[2];
            if (a[1] == 34) set[a[0]] = a[2];
            if (a[1] == 2) blocks.insert(a[0]);
            break;
        case 25: image_sampled[a[0]] = a[6]; image_format[a[0]] = a[7]; break;                /* OpTypeImage */
        case 32: ptr_type[a[0]] = a[2]; storage_class[a[0]] = a[1]; break;                   /* OpTypePointer */
        case 59: var_type[a[1]] = a[0]; CHECK(a[2] != 4 && a[2] != 6, "no workgroup or private memory"); break;      /* OpVariable */
        }
        i += len;
    }
    CHECK(local, "LocalSize 8 8 1");
    for (uint32_t c : caps) CHECK(c == 1 || c == 50, "capability %u (Shader / ImageQuery only)", c);
    int storage = 0, sampled = 0, ubo = 0;
    std::set<uint32_t> seen;
    for (auto &b : binding)
    {
        CHECK(set.count(b.first) && set[b.first] == 0, "binding %u in set 0", b.second);
        CHECK(seen.insert(b.second).second && b.second < 7, "binding %u once, 0..6", b.second);
        const uint32_t pt = var_type[b.first], t = ptr_type[pt], sc = storage_class[pt];
        if (sc == 2) { ubo++; CHECK(b.second == 0 && blocks.count(t), "UBO at 0, a Block"); }      /* Uniform */
        else if (image_sampled.count(t))
        {
            if (image_sampled[t] == 2) { storage++; CHECK((b.second == 4 || b.second == 5) && image_format[t] == 2, "storage %u RGBA16F", b.second); }
            else { sampled++; CHECK(((b.second >= 1 && b.second <= 3) || b.second == 6) && image_sampled[t] == 1, "sampled %u", b.second); }
        }
        else CHECK(false, "binding %u: unexpected kind", b.second);
    }
    CHECK(ubo == 1 && sampled == 4 && storage == 2 && storage <= 4, "1 UBO, 4 sampled, 2 storage (ps5vk: <= 4)");
    printf("SPIR-V: %zu words, 7 bindings (1 UBO, 4 sampled, 2 storage RGBA16F), Wave32 tag, LocalSize 8x8x1, %zu capabilities\n", n,
           caps.size());
}

static bool read_file(const char *p, std::vector<uint8_t> &out)
{
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    out.resize((size_t)ftell(f));
    rewind(f);
    const bool ok = fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}

static void test_packs(int argc, char **argv)
{
    int packs = 0;
    for (int a = 1; a < argc; ++a)
    {
        std::vector<uint8_t> raw;
        CHECK(read_file(argv[a], raw), "read %s", argv[a]);
        HxBundleView v{};
        char err[128] = {};
        if (!hx_bundle_parse(raw.data(), raw.size(), &v, err, sizeof(err)))
        {
            CHECK(false, "%s: %s", argv[a], err);
            continue;
        }
        const bool df = hx_df_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh);
        uint32_t sets = 0, counts[8]{}, colour = 0, colour_sampled = 0;
        for (unsigned i = 0; i < 3; ++i)
        {
            const unsigned copies = i == 0 ? 1 : i == 1 ? F4_RING / 2 : (F4_RING + 1) / 2;
            sets += copies * v.plans[i].count;
            for (unsigned j = 0; j < v.plans[i].count; ++j)
            {
                const auto &job = v.dispatches[v.plans[i].start + j];
                const auto &pipe = v.pipes[job.pipeline];
                for (unsigned k = 0; k < pipe.layout_count; ++k)
                    counts[v.layouts[pipe.layout_first + k].type] += v.layouts[pipe.layout_first + k].count * copies;
                for (uint32_t h = 0; h < job.desc_count; ++h)
                {
                    const auto d = v.descriptor(job.desc_first + h);
                    if (d.resource == HX_MAX_RES_ID + 2u && d.type != 0u && d.type != 6u && d.type != 7u)
                        colour++, colour_sampled += d.type == 2u;
                }
            }
        }
        CHECK(hx_bundle_fits_pool(v, F4_RING, false), "%s: the chain fits", argv[a]);
        CHECK(!df || hx_bundle_fits_pool_passes(v, F4_RING, false, true), "%s: chain + dark-spot fix fit", argv[a]);
        CHECK(colour > 0 && colour == colour_sampled, "%s: the game's colour bound %u times, %u as a sampled image",
              argv[a], colour, colour_sampled);
        printf("%s: %ux%u -> %ux%u, pass %s | sets %u + %u of %u | sampled %u + %u of %u | storage %u + %u of %u | UBO %u + "
               "%u of %u | colour bound %u x (sampled)\n",
               strrchr(argv[a], '/') ? strrchr(argv[a], '/') + 1 : argv[a], v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh,
               df ? "on" : "bypassed", sets, df ? F4_RING : 0u, HX_POOL_SETS, counts[2], df ? HX_DF_SET_COUNTS[2] * F4_RING : 0u,
               HX_POOL_COUNTS[2], counts[3], df ? 2 * F4_RING : 0u, HX_POOL_COUNTS[3], counts[6], df ? F4_RING : 0u,
               HX_POOL_COUNTS[6], colour);
        packs++;
    }
    printf("Model E packs tested: %d\n", packs);
    /* the pool rule itself: one set over the limit fails */
    HxBundleView v{};
    HxBinDispatch jobs[40]{};
    HxBinPlan plans[3]{};
    HxBinPipe pipe{};
    v.dispatches = jobs, v.plans = plans, v.pipes = &pipe;
    for (auto &p : plans) p.count = 27; /* 9 x 27 = 243 sets: + 8 fits 257, + 16 does not */
    const uint32_t none[8] = {};
    CHECK(hx_bundle_fits_pool_passes(v, 8, false, true) && !hx_bundle_fits_pool_passes(v, 8, true, true) &&
              hx_bundle_fits_pool_with(v, 8, 14, none) && !hx_bundle_fits_pool_with(v, 8, 15, none),
          "pool set limit");
    CHECK(hx_bundle_fits_pool(v, 8, true) == hx_bundle_fits_pool_passes(v, 8, true, false), "the filter rule unchanged");
}

int main(int argc, char **argv)
{
    test_pure();
    test_create();
    test_shader();
    test_shader_v21();
    test_fuzz();
    test_memory();
    test_spirv();
    test_packs(argc, argv);
    CHECK(g_live.empty(), "handles left at the end: %zu", g_live.size());
    if (g_fail)
    {
        printf("hx_df_test: %d check(s) FAILED\n", g_fail);
        return 1;
    }
    printf("hx_df_test: all checks passed\n");
    return 0;
}
