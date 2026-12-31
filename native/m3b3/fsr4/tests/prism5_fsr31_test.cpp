// SPDX-License-Identifier: GPL-3.0-only
// Host test of Prism5's FSR 3.1.6 chain (fsr4/prism5_fsr31.inc) and of its hooks in fsr4_f4.inc, with a stub driver
// (run_prism5_fsr31_test.sh):
//   1. the packed shaders unpack to the declared sizes, and each one's own bindings, image formats and constants block are
//      the ones the chain's tables give it (the script runs spirv-val on the unpacked files);
//   2. the four size pairs: the exact bytes, the pool, the images all inside it;
//   3. the constants: jitter, motion scale, sizes, reset / soft reset, the bits of depth and exposure;
//   4. the blocks: dispatch sizes, whose history and depth each slot reads and writes, the uniform-read barrier, our fence
//      in every in-stream barrier, the scalar-cache invalidate behind the exposure's, RCAS's timestamp;
//   5. the reset rule of the render thread; the switch's precedence;
//   6. no room, and every single failing call: a clean refusal; after each teardown nothing is left;
//   7. worker selection, fill, drain and FG-deferred reclaim across changes of family and resolution.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

static int g_fail = 0;
#define CHECK(c, ...)                                                                                                  \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(c))                                                                                                      \
        {                                                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
            if (++g_fail > 20)                                                                                         \
                exit(1);                                                                                               \
        }                                                                                                              \
    } while (0)

/* ---- what the cut text needs of the runtime ---- */
#define G6_PRISM5_FSR31 1
#define G6_HELIXSR_BYOF 1
#define G6_HELIXSR_K_BYOF 1
#define G6_HX_FAST 1
#define G6_HX_STABILITY 0
#define G6_HX_DF 0
#define G6_F4_EXTERNAL 0
#define G6_FSR4_FG 1
#define F4FG_HEADROOM (80ull << 20)
#define F4_RING 8u
#define F4_MAX_WORDS 16384u
#define F4_HEAD 25u
#define F4_TAIL 8u
#define F4_KMAX 35
#define F4_KTAB 14
#define F4_PIPE_EXP F4_KMAX
#define F4_PIPE_RCAS (F4_KMAX + 1)
#define F4_PIPE_HIST (F4_KMAX + 2)
#define F4_NOP1 0xffff1000u
#define F4_NW 2
#define F4_HIST_GX 1
#define F4_HIST_GY 1
#define F4_GAP_BRIDGE 3u
#define P5_FSR31_NVAR 4
#define F4_NVAR (2 + P5_FSR31_NVAR) /* two rows before them: FSR4's and Model E's 1080p to 4K */
typedef struct VmaAllocation_T *VmaAllocation;
typedef struct VmaAllocator_T *VmaAllocator;
typedef struct VmaPool_T *VmaPool;
struct f4_bind
{
    uint8_t role;
};
struct f4_kern
{
    const void *spv;
    uint32_t gx, gy, nb;
    f4_bind b[1];
};
struct f4_variant
{
    const char *name, *what;
    int family;
    uint32_t ow, oh, lw, lh, scratch;
    int nk;
    f4_kern k[F4_KTAB];
};
static f4_variant f4_var_tab[F4_NVAR];
static struct { uint32_t bytes; } f4_w_tab[F4_NW];
static bool f4_w_used(const f4_variant &, int) { return false; }
static uint64_t hx_bundle_need(uint64_t n) { return n; }
struct f4_key
{
    uint32_t w[4][8];
    uint32_t lw, lh, ow, oh;
};
enum { F4S_NONE, F4S_READY, F4S_MISSED };
struct f4_slot
{
    volatile int state;
    uint64_t seq;
    uint32_t words;
    int var;
    uint32_t build, hx_phase;
    bool hxk_reset;
    void *ubo;
    bool rcas;
    f4_key key;
    uint32_t buf[F4_MAX_WORDS];
};
static f4_slot g_f4_slots[F4_RING];
enum { F4P_NONE, F4P_BUILDING, F4P_READY, F4P_DRAINING };
static struct
{
    VkDevice dev;
    VmaAllocator va = (VmaAllocator)8;
    bool dead, rcas_ok, said_barriers, said_rcas, said_first;
    VkCommandBuffer cmd[F4_RING];
    VkDescriptorPool dpool;
    VkDescriptorSet set_hist, set_mid[F4_KMAX], set_slot[F4_RING][4];
    VkDescriptorSetLayout dsl[F4_KMAX + 4];
    VkPipelineLayout pl[F4_KMAX + 4];
    VkPipeline pipe[F4_KMAX + 4];
    VkShaderModule sm[F4_KMAX + 4];
    VkImage vimg[3];
    VmaAllocation vimg_a[3];
    VkImageView vview[3], dview[4] = {(VkImageView)101, (VkImageView)102, (VkImageView)103, (VkImageView)104};
    VkBuffer scratch, wbuf[F4_NW], ubo[F4_RING];
    VmaAllocation scratch_a, wbuf_a[F4_NW], ubo_a[F4_RING];
    void *ubo_map[F4_RING];
    VmaPool pool;
    uint64_t pool_bytes, bytes;
    bool said_key, left_out[F4_NVAR], failed[F4_NVAR], retried[F4_NVAR], said_inflight;
    const char *failure[F4_NVAR];
    int base = 1;
    uint64_t next_call, last_want, drain_label_target, drain_t0, drain_calls;
    int var = -1, phase, step;
    uint32_t build_id = 7, fence_val;
} g_f4;
static std::string g_log, g_failed;
#define F4L(...)                                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        char b_[640];                                                                                                  \
        snprintf(b_, sizeof(b_), __VA_ARGS__);                                                                         \
        g_log += b_;                                                                                                   \
    } while (0)
#define flog(path, ...) F4L(__VA_ARGS__)
static struct { uint64_t memory_ns, compile_ns; int state, kernels; } g_f4_load;
struct f4sc_counts { uint64_t hits, bad, store_failed, stored; };
static f4sc_counts f4sc_n;
static int f4sc_scope, g_drv_quiet;
static bool g_f4_drv_dbg;
static char f4sc_dir[4];
static void lsfg_heap_scope(int) {}
static void lsfg_heap_arena_stats(size_t *, size_t *, size_t *, size_t *, unsigned long long *, unsigned long long *) {}
static void lsfg_heap_arena_misses(unsigned long long *, size_t *) {}
enum { F4L_NONE, F4L_FAILED };
static uint64_t now_ns;
static uint64_t tsc() { return now_ns; }
#define TSC_NS(a, b) ((b) - (a))
static void f4sc_mark(bool) {}
static void f4_mem_report(const char *, uint64_t, bool) {}
static void hx_byof_release() {}
static void hxk_f4_release() {}
static bool f4v_staged() { return false; }
static VkResult f4_dpool_make() { return VK_SUCCESS; }
static uint64_t g_free; /* what the kernel has */
static bool g_drv_pool_bytes = false;
static void f4_device_free(uint64_t *big, uint64_t *sum) { *big = *sum = g_free; }
static size_t lsfg_heap_reclaim() { return 0; }
static bool g_f4_reset_pending, g_f4fg_on, fg_quiet;
static uint64_t g_reclaim_bytes;
static const char *g_reclaim_reason;
static bool f4fg_tearing_down() { return false; }
static bool f4fg_reset_quiesced() { return fg_quiet; }
static void f4_kernel_free(uint64_t *big, uint64_t *sum) { f4_device_free(big, sum); }
static int g_sharp, g_color, g_f4_nots, g_f4_hist_off;
static int f4_sharp_now() { return g_sharp; }
static int f4_color_now() { return g_color; }
static const char *const k_f4_sharp_name[4] = {"OFF", "LOW", "MED", "HIGH"}, *const k_f4_color_name[4] = {"OFF", "A", "B", "C"};
static const uint32_t k_f4_ts_packet[3] = {0xc0064900u, 0x0030c528u, 0x63000000u};
static uint64_t g_stamps[F4_RING][3];
static uint64_t *f4_ts(uint32_t i, uint32_t t) { return &g_stamps[i][t]; }
static uint64_t *f4_ts_rcas(uint32_t i) { return &g_stamps[i][2]; }
static uint32_t g_marker, g_fence;
static uint32_t *f4_marker() { return &g_marker; }
static uint32_t *f4_fence() { return &g_fence; }
static void ps5vk_flush_cpu_cache(const void *, size_t) {}
static void ps5vk_ps5_set_raw_view(VkImageView, const uint32_t *) {}
static int hx_byof_record_slot(VkCommandBuffer, uint64_t, f4_slot &) { return 0; }
static int hxk_f4_record_slot(VkCommandBuffer, uint64_t, f4_slot &) { return 0; }
static bool hxk_f4_ro_weights() { return false; }
static const uint32_t k_hxk_scalar_inv[8] = {0xc0065800u, 0x80000000u, 0u, 0u, 0u, 0u, 0x19u, 0x00020380u};
static std::set<std::string> g_sw;
static bool sw_on(const char *f) { return g_sw.count(f) != 0; }
static bool g_busy;
static bool f4k_busy() { return g_busy; }
#define UL_FLAG_TAA "taa"
#define HXK_HYBRID_FLAG "hybrid"
#define HXK_BYOF_FLAG "k"
#define HX_FAST_FLAG "fast"
#define HX_BYOF_FLAG "e"
#define F4_FLAG_FULL "full"
#define F4_FLAG "fsr4"

/* ---- the driver ---- */
template <class H> static unsigned long long id(H h) { return (unsigned long long)(uintptr_t)h; }
static int g_calls, g_bad = -1; /* the driver calls that can fail, and the one that does */
static std::string g_bad_what;
static bool fails(const char *what)
{
    const bool f = g_calls++ == g_bad;
    if (f)
        g_bad_what = what;
    return f;
}
static std::set<uint64_t> g_live;
static uint64_t g_next = 1000;
template <class H> static H mk()
{
    g_live.insert(++g_next);
    return (H)(uintptr_t)g_next;
}
template <class H> static void gone(H h) { CHECK(g_live.erase(id(h)) == 1, "destroyed twice or never made: %llx", id(h)); }
static std::map<uint64_t, std::vector<uint8_t>> g_mem;
static uint32_t g_allocs; /* in the pool */

static bool room(uint64_t n)
{
    if (g_f4.bytes + n > g_f4.pool_bytes)
        return false;
    g_f4.bytes += n;
    ++g_allocs;
    return true;
}
static bool f4_image(uint32_t w, uint32_t h, VkFormat fmt, bool storage, bool sampled, VkImage *img, VmaAllocation *a,
                     VkImageView *view, const char *what, VmaPool = VK_NULL_HANDLE, bool inside = false)
{
    CHECK(storage && sampled && inside, "%s: storage + sampled, inside the pool only", what);
    const uint64_t texel = fmt == VK_FORMAT_R16G16B16A16_SFLOAT ? 8u : 4u;
    /* as ps5vk lays an image out: rows of whole 256 bytes */
    if (fails(what) || !room(((w * texel + 255u) & ~255ull) * h))
    {
        *img = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *view = VK_NULL_HANDLE;
        return false;
    }
    *img = mk<VkImage>(), *a = mk<VmaAllocation>(), *view = mk<VkImageView>();
    g_mem[id(*a)].assign(64, 0xcd);
    return true;
}
static bool f4_buffer(uint32_t bytes, VkBufferUsageFlags usage, VkBuffer *b, VmaAllocation *a, void **map, const char *what,
                      bool inside = false)
{
    CHECK(inside && usage == (VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
          "the constants are read as uniforms and written as storage");
    if (fails(what) || !room(bytes))
    {
        *b = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *map = nullptr;
        return false;
    }
    *b = mk<VkBuffer>(), *a = mk<VmaAllocation>();
    g_mem[id(*a)].assign(bytes, 0xcd);
    *map = g_mem[id(*a)].data();
    return true;
}
static VkResult vmaMapMemory(VmaAllocator, VmaAllocation a, void **p)
{
    if (fails("map"))
        return VK_ERROR_MEMORY_MAP_FAILED;
    *p = g_mem[id(a)].data();
    return VK_SUCCESS;
}
static void vmaUnmapMemory(VmaAllocator, VmaAllocation) {}
static void vmaDestroyImage(VmaAllocator, VkImage i, VmaAllocation a) { gone(i), gone(a), g_mem.erase(id(a)), --g_allocs; }
static void vmaDestroyBuffer(VmaAllocator, VkBuffer b, VmaAllocation a) { gone(b), gone(a), g_mem.erase(id(a)), --g_allocs; }
struct VmaDetailedStatistics { struct { uint32_t allocationCount; } statistics; };
static void vmaCalculatePoolStatistics(VmaAllocator, VmaPool, VmaDetailedStatistics *s) { s->statistics.allocationCount = g_allocs; }
static void vmaDestroyPool(VmaAllocator, VmaPool p) { gone(p); }
enum VmaMemoryUsage { VMA_MEMORY_USAGE_CPU_TO_GPU = 1 };
struct VmaAllocationCreateInfo { VmaMemoryUsage usage; };
struct VmaPoolCreateInfo { uint32_t memoryTypeIndex; uint64_t blockSize, minBlockCount, maxBlockCount; };
static VkResult vmaFindMemoryTypeIndex(VmaAllocator, uint32_t, const VmaAllocationCreateInfo *, uint32_t *t)
{
    *t = 0;
    return VK_SUCCESS;
}
static VkResult vmaCreatePool(VmaAllocator, const VmaPoolCreateInfo *, VmaPool *p)
{
    if (fails("pool"))
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    *p = mk<VmaPool>();
    return VK_SUCCESS;
}

struct Write
{
    VkDescriptorType type;
    uint64_t view, sampler, buffer, range;
};
static std::map<uint64_t, std::map<uint32_t, Write>> g_sets;
static std::map<uint64_t, std::map<uint32_t, VkDescriptorType>> g_layouts;
static std::map<uint64_t, uint64_t> g_set_layout;
struct Dispatch
{
    uint64_t pipe, set;
    uint32_t x, y, z;
    bool uniform_barrier;
};
static std::vector<Dispatch> g_block;
static uint64_t g_pipe, g_set;
static std::map<VkDescriptorType, uint32_t> g_pool_left;
static uint32_t g_sets_left;
extern "C" {
void vkDestroyImageView(VkDevice, VkImageView v, const VkAllocationCallbacks *) { gone(v); }
VkResult vkCreateSampler(VkDevice, const VkSamplerCreateInfo *i, const VkAllocationCallbacks *, VkSampler *s)
{
    if (fails("sampler"))
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    CHECK(i->magFilter == VK_FILTER_LINEAR && i->addressModeU == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, "linear, clamped");
    *s = mk<VkSampler>();
    return VK_SUCCESS;
}
void vkDestroySampler(VkDevice, VkSampler s, const VkAllocationCallbacks *) { gone(s); }
VkResult vkCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo *i, const VkAllocationCallbacks *,
                                     VkDescriptorSetLayout *l)
{
    if (fails("set layout"))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *l = mk<VkDescriptorSetLayout>();
    for (uint32_t b = 0; b < i->bindingCount; b++)
        g_layouts[id(*l)][i->pBindings[b].binding] = i->pBindings[b].descriptorType;
    return VK_SUCCESS;
}
void vkDestroyDescriptorSetLayout(VkDevice, VkDescriptorSetLayout l, const VkAllocationCallbacks *) { gone(l); }
VkResult vkCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo *i, const VkAllocationCallbacks *, VkPipelineLayout *l)
{
    if (fails("pipeline layout"))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    CHECK(i->pushConstantRangeCount == 0, "no push constants");
    *l = mk<VkPipelineLayout>();
    return VK_SUCCESS;
}
void vkDestroyPipelineLayout(VkDevice, VkPipelineLayout l, const VkAllocationCallbacks *) { gone(l); }
VkResult vkCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo *, const VkAllocationCallbacks *, VkShaderModule *m)
{
    if (fails("module"))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *m = mk<VkShaderModule>();
    return VK_SUCCESS;
}
void vkDestroyShaderModule(VkDevice, VkShaderModule m, const VkAllocationCallbacks *)
{
    if (m)
        gone(m);
}
VkResult vkCreateComputePipelines(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *,
                                  const VkAllocationCallbacks *, VkPipeline *p)
{
    *p = VK_NULL_HANDLE;
    if (fails("pipeline"))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *p = mk<VkPipeline>();
    return VK_SUCCESS;
}
void vkDestroyPipeline(VkDevice, VkPipeline p, const VkAllocationCallbacks *) { gone(p); }
VkResult vkCreateDescriptorPool(VkDevice, const VkDescriptorPoolCreateInfo *i, const VkAllocationCallbacks *, VkDescriptorPool *p)
{
    if (fails("descriptor pool"))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *p = mk<VkDescriptorPool>();
    g_sets_left = i->maxSets;
    g_pool_left.clear();
    for (uint32_t k = 0; k < i->poolSizeCount; k++)
        g_pool_left[i->pPoolSizes[k].type] = i->pPoolSizes[k].descriptorCount;
    return VK_SUCCESS;
}
void vkDestroyDescriptorPool(VkDevice, VkDescriptorPool p, const VkAllocationCallbacks *) { gone(p), g_sets.clear(); }
VkResult vkAllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo *i, VkDescriptorSet *s)
{
    if (fails("set") || g_sets_left == 0)
        return VK_ERROR_OUT_OF_POOL_MEMORY;
    --g_sets_left;
    for (const auto &[b, t] : g_layouts[id(i->pSetLayouts[0])])
        if (g_pool_left[t]-- == 0)
        {
            CHECK(false, "the descriptor pool is short of type %d", (int)t);
            return VK_ERROR_OUT_OF_POOL_MEMORY;
        }
    *s = (VkDescriptorSet)(uintptr_t)++g_next; /* goes with its pool */
    g_set_layout[id(*s)] = id(i->pSetLayouts[0]);
    g_sets[id(*s)];
    return VK_SUCCESS;
}
void vkUpdateDescriptorSets(VkDevice, uint32_t n, const VkWriteDescriptorSet *w, uint32_t, const VkCopyDescriptorSet *)
{
    CHECK(n == 1, "one write a call");
    Write d = {w->descriptorType, 0, 0, 0, 0};
    if (w->pImageInfo)
        d.view = id(w->pImageInfo->imageView), d.sampler = id(w->pImageInfo->sampler);
    if (w->pBufferInfo)
        d.buffer = id(w->pBufferInfo->buffer), d.range = w->pBufferInfo->range;
    CHECK(g_layouts[g_set_layout[id(w->dstSet)]].at(w->dstBinding) == d.type, "a write of another type than the layout's");
    g_sets[id(w->dstSet)][w->dstBinding] = d;
}
VkResult vkResetCommandBuffer(VkCommandBuffer, VkCommandBufferResetFlags)
{
    g_block.clear();
    return VK_SUCCESS;
}
VkResult vkBeginCommandBuffer(VkCommandBuffer, const VkCommandBufferBeginInfo *) { return VK_SUCCESS; }
VkResult vkEndCommandBuffer(VkCommandBuffer) { return VK_SUCCESS; }
void vkCmdBindPipeline(VkCommandBuffer, VkPipelineBindPoint, VkPipeline p) { g_pipe = id(p); }
void vkCmdBindDescriptorSets(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet *s,
                             uint32_t, const uint32_t *)
{
    g_set = id(*s);
}
void vkCmdDispatch(VkCommandBuffer, uint32_t x, uint32_t y, uint32_t z) { g_block.push_back({g_pipe, g_set, x, y, z, false}); }
void vkCmdPipelineBarrier(VkCommandBuffer, VkPipelineStageFlags src, VkPipelineStageFlags dst, VkDependencyFlags, uint32_t n,
                          const VkMemoryBarrier *b, uint32_t, const VkBufferMemoryBarrier *, uint32_t,
                          const VkImageMemoryBarrier *)
{
    const VkAccessFlags all = VK_ACCESS_UNIFORM_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    g_block.back().uniform_barrier = n == 1 && src == VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT && dst == src &&
                                     b->srcAccessMask == VK_ACCESS_SHADER_WRITE_BIT && (b->dstAccessMask & all) == all;
}
}
/* as ps5vk: each dispatch's packets (here 11 words, its number in the second), then its own barrier on its own fence */
static uint32_t g_drop_barrier = ~0u;
static uint32_t ps5vk_ps5_build_inline(VkCommandBuffer, uint32_t *out, uint32_t max, const void *, uint32_t, uint32_t *, uint32_t)
{
    uint32_t n = 0;
    for (uint32_t d = 0; d < g_block.size(); d++)
    {
        if (n + 28u > max)
            return 0;
        for (uint32_t i = 0; i < 11u; i++)
            out[n++] = i == 1u ? 0xd15b0000u + d : 0xc0de0000u;
        if (d == g_drop_barrier)
            continue;
        const uint32_t b[17] = {0xc0064900u, 0x0000c52du, 0x20000000u, 0x1000u, 0x2u, d + 1u, 0u, 0u, 0xc0079300u,
                                0x06000015u, 0x1000u, 0x2u, d + 1u, 0u, UINT32_MAX, UINT32_MAX, 10u};
        memcpy(out + n, b, sizeof(b));
        n += 17u;
    }
    return n;
}

#include "families.inc"
#include "finish_part.inc"
#include "spv_inflate.h"
static void f4_variant_destroy(void);
static void f4_variant_fail(const char *why, bool = false, bool = false)
{
    g_failed = why;
    f4_variant_destroy();
}
#include "prism5_fsr31.inc"
#include "hooks.inc"

/* f4_apply_after's own lines */
static bool reset_rule(uint64_t call, uint64_t g_f4_last_call, uint64_t use, uint64_t hx_previous_seq,
                       uint32_t hx_previous_build, bool cut, int var, bool *hard)
{
    static const int g_f4_gapreset = 0, jmode = 0, hx_previous_jitter = 0;
    static f4_slot slot;
    slot.build = 7;
    const f4_slot *const s = &slot;
    const bool helix = false, helix_k = false;
#include "reset_rule.inc"
    *hard = cut || p5_new;
    return reset;
}

/* ---- 1. the shaders ---- */
static void shaders(const char *dir)
{
    for (int k = 0; k < P5_PASSES; k++)
    {
        const uint32_t words = g_prism5_fsr31_spv_words[k];
        std::vector<uint32_t> w(words);
        CHECK(spv_inflate::unpack(g_prism5_fsr31_spv_packed[k], (uint8_t *)w.data(), words * 4u), "shader %d unpacks", k);
        CHECK(w[0] == 0x07230203u, "shader %d is SPIR-V", k);
        std::map<uint32_t, uint32_t> binding, set, top; /* id: decoration; a struct's highest member offset */
        std::map<uint32_t, std::vector<uint32_t>> op;   /* id: its type's or variable's words */
        for (uint32_t p = 5; p < words;)
        {
            const uint32_t len = w[p] >> 16, o = w[p] & 0xffffu;
            if (len == 0 || p + len > words)
            {
                CHECK(false, "shader %d: a broken instruction at %u", k, p);
                return;
            }
            if (o == 71 && w[p + 2] == 33) binding[w[p + 1]] = w[p + 3];
            if (o == 71 && w[p + 2] == 34) set[w[p + 1]] = w[p + 3];
            if (o == 72 && w[p + 3] == 35 && w[p + 4] > top[w[p + 1]]) top[w[p + 1]] = w[p + 4];
            if (o >= 19 && o <= 33) op[w[p + 1]].assign(&w[p], &w[p] + len);
            if (o == 59) op[w[p + 2]].assign(&w[p], &w[p] + len);
            CHECK(!(o == 59 && w[p + 3] == 9), "shader %d: push constants", k);
            p += len;
        }
        CHECK(binding.size() == P5_PASS[k].n, "shader %d: %zu bindings, the table has %u", k, binding.size(), P5_PASS[k].n);
        for (const auto &[v, b] : binding)
        {
            CHECK(set[v] == 0 && b < P5_PASS[k].n, "shader %d binding %u", k, b);
            if (b >= P5_PASS[k].n)
                continue;
            const uint32_t sc = op.at(v)[3], t = op.at(op.at(v)[1])[3]; /* the pointer's target */
            const uint32_t kind = op.at(t)[0] & 0xffffu;                /* 25 image, 27 image + sampler, 30 struct */
            const P5Bind &e = P5_PASS[k].b[b];
            VkDescriptorType is = VK_DESCRIPTOR_TYPE_MAX_ENUM;
            if (kind == 27) is = P5_C;
            if (kind == 25) is = op.at(t)[7] == 2 ? P5_S : P5_T;
            if (kind == 30) is = sc == 12 ? P5_B : P5_U;
            CHECK(is == (VkDescriptorType)e.type, "shader %d binding %u is type %d, the table says %d", k, b, (int)is, e.type);
            if (is == P5_U || is == P5_B)
                /* the exposure's buffer is one array of words; RCAS's block names the last word, the others end at fsr_flags */
                CHECK(top[t] == (is == P5_B ? 0u : k == P5_RCAS ? 124u : 120u), "shader %d: the constants' last word is at %u", k,
                      top[t]);
            if (is == P5_S && !(e.what & P5_GAME))
            {
                const VkFormat f = p5_image(e.what & 0xff, 1920, 1080, 3840, 2160).fmt;
                const uint32_t want = f == VK_FORMAT_R16G16B16A16_SFLOAT ? 2u : f == VK_FORMAT_R32_SFLOAT ? 3u : 4u;
                const uint32_t has = op.at(t)[8]; /* 0: the shader does not say */
                CHECK(has == want || has == 0u, "shader %d binding %u: image format %u, ours %u", k, b, has, want);
            }
        }
        FILE *const f = fopen((std::string(dir) + "/p5_" + std::to_string(k) + ".spv").c_str(), "wb");
        CHECK(f && fwrite(w.data(), 4, words, f) == words, "write the shader for spirv-val");
        if (f)
            fclose(f);
    }
}

/* ---- the worker's build of row v: the pool, then the steps ---- */
static bool build(int v)
{
    g_failed.clear();
    g_f4.var = v;
    g_f4.step = 0;
    g_f4.phase = F4P_BUILDING;
    if (!f4_pool_ensure_need(v, f4_variant_pool_bytes(v)))
    {
        f4_variant_fail("NOT ENOUGH MEMORY");
        return false;
    }
    const f4_variant &V = f4_var_tab[v];
    for (int n = 1; n < 20; n++)
    {
        const bool live = p5_build_step(V);
        if (!g_failed.empty())
            return false;
        if (live)
        {
            CHECK(n == f4_build_steps(V), "%d steps, the progress line counts %d", n, f4_build_steps(V));
            return true;
        }
    }
    CHECK(false, "the build does not end");
    return false;
}
static void empty(const char *when)
{
    CHECK(g_live.empty() && g_sets.empty() && !g_f4.pool && g_f4.pool_bytes == 0 && g_f4.bytes == 0 && g_allocs == 0 && g_mem.empty(),
          "%s: %zu objects, %u allocations, %.1f MiB left", when, g_live.size(), g_allocs, (double)g_f4.pool_bytes / 1048576.0);
    CHECK(!p5_live.linear && !p5_live.dpool && !p5_live.rcas && !p5_live.img[0] && !p5_live.set[0][0] && g_f4.var == -1,
          "%s: the state is not the first one", when);
}
static uint64_t bound(uint64_t set, uint32_t b) { return g_sets[set].at(b).view; }

/* ---- 4. more than two rings of blocks of a live chain ---- */
static void blocks(const f4_variant &V, uint32_t pw, uint32_t ph)
{
    f4_key K = {};
    K.lw = V.lw, K.lh = V.lh, K.ow = V.ow, K.oh = V.oh;
    uint64_t hist = 0, depth = 0, luma = 0; /* what the block before wrote */
    for (uint64_t seq = 5; seq < 5 + 2 * F4_RING + 1; seq++)
    {
        const uint32_t slot = (uint32_t)(seq % F4_RING);
        const bool want_rcas = seq % 3u != 0u;
        g_sharp = seq % 3u == 1u ? 2 : 0;
        g_color = seq % 3u == 2u ? 1 : 0;
        g_f4_nots = seq == 10u;
        const uint32_t v0 = g_f4.fence_val;
        CHECK(f4_build_slot(seq, K), "block %llu", (unsigned long long)seq);
        const f4_slot &s = g_f4_slots[slot];
        const uint32_t nd = want_rcas ? 5u : 4u;
        CHECK(g_block.size() == nd && s.rcas == want_rcas && s.ubo == g_f4.ubo_map[slot], "%zu dispatches", g_block.size());
        if (g_block.size() != nd)
            return;
        const uint32_t gx[5] = {1, (pw + 7) / 8, (pw + 7) / 8, (V.ow + 7) / 8, (V.ow + 7) / 8};
        const uint32_t gy[5] = {1, (ph + 7) / 8, (ph + 7) / 8, (V.oh + 7) / 8, (V.oh + 7) / 8};
        for (uint32_t d = 0; d < nd; d++)
        {
            const Dispatch &D = g_block[d];
            CHECK(D.x == gx[d] && D.y == gy[d] && D.z == 1 && D.pipe == id(g_f4.pipe[d]), "dispatch %u: %ux%u", d, D.x, D.y);
            CHECK(D.uniform_barrier, "dispatch %u: no shader write -> uniform read barrier behind it", d);
            CHECK(g_sets[D.set].size() == P5_PASS[d].n, "dispatch %u: a binding without a write", d);
            for (const auto &[b, w] : g_sets[D.set])
                if (w.buffer)
                    CHECK(w.buffer == id(g_f4.ubo[slot]) && w.range == 128, "the block's own constants");
                else
                    CHECK(w.view && (w.type == P5_C) == (w.sampler != 0), "dispatch %u binding %u: view, sampler", d, b);
        }
        const uint64_t exp = g_block[0].set, pre = g_block[1].set, rea = g_block[2].set, ups = g_block[3].set;
        CHECK(bound(exp, 0) == 103 && bound(pre, 0) == 103 && bound(pre, 1) == 102 && bound(pre, 2) == 101 &&
                  bound(ups, 0) == 103 && bound(ups, 1) == 102 && bound(ups, 2) == 101 && bound(ups, 7) == 104,
              "the game's colour, depth, motion and output");
        CHECK(bound(rea, 1) == bound(pre, 6) && bound(rea, 2) != bound(pre, 6) && bound(rea, 3) != bound(rea, 6) &&
                  bound(ups, 4) != bound(ups, 8) && bound(rea, 0) == bound(pre, 5) && bound(ups, 3) == bound(rea, 5) &&
                  bound(ups, 5) == bound(exp, 1) && bound(pre, 3) == bound(exp, 1), "this block's images feed its next pass");
        if (hist)
            CHECK(bound(ups, 4) == hist && bound(rea, 2) == depth && bound(rea, 3) == luma,
                  "block %llu reads what the block before it wrote", (unsigned long long)seq);
        hist = bound(ups, 8), depth = bound(pre, 6), luma = bound(rea, 6);
        if (want_rcas)
            CHECK(bound(g_block[4].set, 0) == hist && bound(g_block[4].set, 2) == 104 && bound(g_block[4].set, 1) == bound(exp, 1),
                  "RCAS reads this block's history");

        /* the words: stamp, opening barrier, invalidate | exposure, barrier, invalidate | the rest | stamp */
        const uint32_t *const w = s.buf;
        const bool ts = !g_f4_nots;
        const uint32_t rc = want_rcas && ts ? 8u : 0u;
        CHECK(s.words == F4_HEAD + 8u + 28u * nd + 8u + rc + F4_TAIL, "%u words", s.words);
        const auto inv = [&](uint32_t p) { return !memcmp(w + p, k_hxk_scalar_inv, 32); };
        const auto stamp = [&](uint32_t p, const uint64_t *at) {
            return ts ? w[p] == k_f4_ts_packet[0] && w[p + 1] == k_f4_ts_packet[1] && w[p + 3] == (uint32_t)(uintptr_t)at
                      : w[p] == F4_NOP1 && w[p + 7] == F4_NOP1;
        };
        CHECK(stamp(0, f4_ts(slot, 0)) && stamp(s.words - 8u, f4_ts(slot, 1)), "the stamps around the block");
        CHECK(f4_is_barrier(w + 8) && w[8 + 5] == v0 + 1u && inv(25), "the opening barrier, then the scalar cache");
        uint32_t p = 33, ninv = 0;
        for (uint32_t d = 0; d < nd; d++)
        {
            if (d == 4 && ts)
            {
                CHECK(stamp(p, f4_ts_rcas(slot)), "RCAS's stamp in front of it");
                p += 8;
            }
            CHECK(w[p + 1] == 0xd15b0000u + d, "dispatch %u at word %u", d, p);
            p += 11;
            CHECK(f4_is_barrier(w + p) && w[p + 3] == (uint32_t)(uintptr_t)&g_fence &&
                      w[p + 4] == (uint32_t)((uint64_t)(uintptr_t)&g_fence >> 32) && w[p + 5] == v0 + 2u + d,
                  "dispatch %u: its barrier on our fence, values rising", d);
            p += 17;
            if (inv(p))
            {
                ++ninv, p += 8;
                CHECK(d == 0, "the invalidate is the exposure's");
            }
        }
        CHECK(ninv == 1 && p == s.words - 8u, "one invalidate between the exposure and prepare");
    }
    g_f4_nots = g_sharp = g_color = 0;
    /* the driver without its in-stream barrier: off for the session, never a block without one */
    g_drop_barrier = 1;
    CHECK(!f4_build_slot(40, K) && g_f4.dead && g_f4_slots[0].state != F4S_READY, "a missing barrier refuses the block");
    g_drop_barrier = ~0u;
    g_f4.dead = g_f4.said_barriers = false;
}

static float as_f(uint32_t w)
{
    float f;
    memcpy(&f, &w, 4);
    return f;
}
/* ---- 3. the constants ---- */
static void constants()
{
    uint32_t w[32];
    P5Frame f = {.lw = 1920, .lh = 1080, .ow = 3840, .oh = 2160, .build = 77, .grade = 0x123, .jx = 0.25f, .jy = -0.125f,
                 .mv = 1.0f, .sharp = 0.7f, .reset = false, .hard = false};
    p5_constants(w, f);
    const float want[16] = {1.f / 3840, 1.f / 2160, 2.f, 2.f, .5f, .5f, .25f, -.125f,
                            1.f / 1920, 1.f / 1080, 3840, 2160, 1920, 1080, 0, 0};
    for (int i = 0; i < 16; i++)
        CHECK(as_f(w[i]) == want[i], "word %d: %g, not %g", i, (double)as_f(w[i]), (double)want[i]);
    CHECK(w[16] == 3840 && w[17] == 2160 && w[18] == 0 && w[19] == 1920 && w[20] == 1080, "the sizes, no reset");
    CHECK(as_f(w[21]) == 1.f && as_f(w[22]) == 1.f && w[23] == 6u && as_f(w[24]) == .7f && w[25] == 0x123 && w[26] == 77 &&
              w[27] == 0, "pre-exposure 1, keep alpha + reversed depth, sharpness, grade, build");
    CHECK(w[28] == (540u << 16 | 960u) && as_f(w[29]) == 1.f && w[30] == 2u && w[31] == 0, "prep 960x540, automatic exposure");
    /* a reset changes the two reset words and nothing else: the shaders take no history on it */
    uint32_t h[32], r[32];
    f.reset = true;
    p5_constants(r, f);
    f.hard = true;
    p5_constants(h, f);
    for (int i = 0; i < 32; i++)
        CHECK(i == 18   ? r[i] == 1 && h[i] == 1
              : i == 30 ? r[i] == 18u && h[i] == 2u
                        : r[i] == w[i] && h[i] == w[i], "reset, word %d", i);
    f = {.lw = 1280, .lh = 720, .ow = 2560, .oh = 1440, .build = 1, .grade = 0, .jx = 0, .jy = 0, .mv = 0.5f, .sharp = 0,
         .reset = false, .hard = false};
    std::vector<uint8_t> u(128); /* ASan: never past the 128 bytes */
    p5_patch_ubo(u.data(), f);
    memcpy(w, u.data(), 128);
    CHECK(w[28] == (360u << 16 | 640u) && as_f(w[8]) == .5f / 1280 && as_f(w[9]) == .5f / 720,
          "720p: prep 640x360, the motion test's factor");
}

/* Drive the worker with a deterministic render thread, GPU marker and FG reset gate.
 * E and FAST use a tracked buffer in their own pool in place of network dispatches. */
static bool g_ul_on = true, f4sc_marked;
static int g_f4_live_var = -1, g_f4_inflight;
static uint64_t g_f4_rdrain_t0, g_flip_seq, g_f4_mark_at;
static uint32_t label_word, *g_label = &label_word;
static constexpr unsigned F4_MARK_BLOCKS = 120;
static struct { bool memory; } f4_wait[F4_NVAR];
static struct { uint64_t calls, inserted, last_seq, builds, key_bad, build_fails, p5_build_fails; } g_f4c;
static bool f4q_4k_hold() { return false; }
static bool hxk_f4_dump_hold() { return false; }
static bool hxk_format_changed(int) { return false; }
static bool hx_fast_changed(int) { return false; }
static bool f4_taa_warming() { return false; }
static bool ul_reset_open() { return false; }
static void f4_cache_start_once() {}
static void f4_base_step() { CHECK(false, "base already initialized"); }
static void f4_build_tick()
{
    const int v = g_f4.var;
    if (!g_f4.step)
        CHECK(f4_pool_ensure_need(v, f4_variant_pool_bytes(v)), "worker pool");
    if (f4_fam_p5(f4_var_tab[v].family))
    {
        if (!p5_build_step(f4_var_tab[v])) return;
    }
    else
    {
        CHECK(f4_fam_e(f4_var_tab[v].family), "E or FAST");
        CHECK(f4_buffer(128, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        &g_f4.ubo[0], &g_f4.ubo_a[0], &g_f4.ubo_map[0], "E mock", true), "E allocation");
    }
    g_f4.phase = F4P_READY;
}
static struct { uint64_t origin; bool initial_logged; unsigned initial_retries; } hx_live, hxk_live;
static uint64_t g_f4_use, g_f4_built;
static f4_key published;
static bool fail_slot;
static void f4_predict(uint64_t, uint64_t, f4_key *K) { *K = published; }
static bool f4_key_ok(const f4_key &K, const f4_variant &V)
{
    return K.lw == V.lw && K.lh == V.lh && K.ow == V.ow && K.oh == V.oh;
}
static bool worker_slot(uint64_t seq, const f4_key &K)
{
    if (fail_slot) return false;
    if (f4_fam_p5(f4_var_tab[g_f4.var].family)) return f4_build_slot(seq, K);
    g_f4_slots[seq % F4_RING].state = F4S_READY;
    return true;
}
#include "worker.inc"

static void worker_switches()
{
    g_free = 512ull << 20;
    g_f4fg_on = true;
    f4_var_tab[0] = f4_var_tab[1];
    f4_var_tab[0].name = "E FAST";
    f4_var_tab[0].family = 5;
    f4_var_tab[0].ow = 2560;
    f4_var_tab[0].oh = 1440;
    const auto tick = [](int v) {
        const auto &V = f4_var_tab[v < 0 ? 1 : v];
        f4_key K = {};
        K.lw = v < 0 ? V.ow : V.lw;
        K.lh = v < 0 ? V.oh : V.lh;
        K.ow = V.ow;
        K.oh = V.oh;
        published = K;
        worker(v < 0 ? 0 : V.family + 1, K);
    };
    int prev = -1;
    for (int v : {F4_P5_AT, 0, 1, -1, F4_P5_AT + 3, -1})
    {
        if (prev >= 0)
        {
            const auto pool = g_f4.pool;
            const auto bytes = g_f4.pool_bytes;
            const auto objects = g_live;
            g_f4_inflight = 1;
            tick(v);
            CHECK(g_f4.phase == F4P_DRAINING && g_f4_live_var == -1, "unpublish before retirement");
            for (const auto &s : g_f4_slots) CHECK(s.state != F4S_READY, "cancel queued blocks");
            now_ns += 4000000000ull;
            g_marker = g_f4c.last_seq;
            tick(v);
            CHECK(g_f4.pool == pool && g_live == objects, "busy render thread protects the chain");
            ++g_f4c.last_seq; // final insertion completes while the worker waits
            g_f4_inflight = 0;
            tick(v);
            CHECK(g_f4.pool == pool && g_live == objects, "delayed marker protects the chain");
            g_f4_reset_pending = true;
            fg_quiet = false;
            g_marker = g_f4c.last_seq;
            tick(v);
            CHECK(g_f4.phase == F4P_NONE && g_reclaim_bytes == bytes, "defer reclaim until FG is quiet");
            empty("retired");
            fg_quiet = true;
            f4_pool_reclaim_pending();
            CHECK(!g_reclaim_bytes, "FG reclaim");
            g_f4_reset_pending = false;
        }
        tick(v);
        if (v >= 0)
        {
            for (int i = 0; i < 20 && g_f4.phase == F4P_BUILDING; ++i) tick(v);
            g_f4_use = g_f4c.last_seq + 1;
            g_f4_built = g_f4_use - 1;
            // Inject a failed fill in each family, then retry the same slot.
            fail_slot = true;
            tick(v);
            fail_slot = false;
            CHECK(g_f4c.p5_build_fails == (v == F4_P5_AT + 3 ? 2u : 1u), "Prism5 failures exclude E and FAST");
            tick(v);
            CHECK(g_f4.phase == F4P_READY && g_f4_live_var == v && g_f4.pool &&
                  g_f4_slots[g_f4_use % F4_RING].state == F4S_READY, "publish and record row %d", v);
            g_f4c.last_seq = g_f4_use;
            ++g_f4c.inserted;
        }
        else
            empty("ROCKSTAR NATIVE");
        prev = v;
    }
    CHECK(g_f4c.build_fails == 4 && g_f4c.p5_build_fails == 2, "per-family failure accounting");
    g_f4fg_on = false;
    puts("  worker: Prism5 -> E FAST -> E -> ROCKSTAR NATIVE -> Prism5, FG on, delayed retirement, clean teardown");
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    shaders(argv[1]);
    constants();
    static_assert(f4_fam_p5(6) && !f4_fam_p5(5) && !f4_fam_e(6) && !f4_fam_k(6) && F4_P5_AT == 2 && P5_MODE == 7);
    f4_var_tab[0].name = "fsr4", f4_var_tab[1].name = "e", f4_var_tab[1].family = 2;
    for (int i = 0; i < 2; i++)
        f4_var_tab[i].lw = 1920, f4_var_tab[i].lh = 1080, f4_var_tab[i].ow = 3840, f4_var_tab[i].oh = 2160;
    p5_rows();
    CHECK(f4_has_pair(6, 1280, 720, 3840, 2160) && !f4_has_pair(-1, 1280, 720, 3840, 2160) &&
              f4_has_pair(-1, 1920, 1080, 3840, 2160), "the menu's \"any chain\" does not count these rows");

    /* 5. the switch */
    const auto mode = [](std::set<std::string> s) {
        g_sw = std::move(s);
        return f4_picked_mode();
    };
    const std::string P5 = P5_FSR31_FLAG;
    CHECK(mode({P5}) == 0 && mode({"taa"}) == 0 && mode({"taa", P5}) == P5_MODE, "with GAME TAA only");
    CHECK(mode({"taa", P5, "e"}) == 3 && mode({"taa", P5, "k"}) == 4 && mode({"taa", P5, "hybrid"}) == 5 &&
              mode({"taa", P5, "fast"}) == 6 && mode({"taa", P5, "fsr4"}) == 1 && mode({"taa", P5, "full"}) == 2,
          "every other upscaler wins");
    g_busy = true;
    CHECK(mode({"taa", P5}) == 0, "a capture's GAME TAA is the game's");
    g_busy = false;
    bool hard;
    const int v = F4_P5_AT;
    CHECK(!reset_rule(101, 100, 11, 10, 7, false, v, &hard) && !hard, "the next frame, the next block: history kept");
    CHECK(!reset_rule(102, 100, 11, 10, 7, false, v, &hard), "one frame without a block: bridged, the pair still alternates");
    CHECK(reset_rule(101, 100, 12, 10, 7, false, v, &hard) && !hard, "a block left out: the parity is wrong, a soft reset");
    CHECK(reset_rule(140, 100, 11, 10, 7, false, v, &hard) && !hard, "a long gap: a soft reset");
    CHECK(reset_rule(101, 100, 11, 10, 6, false, v, &hard) && hard, "another chain: a hard reset");
    CHECK(reset_rule(101, 100, 11, 10, 7, true, v, &hard) && hard, "a camera cut: a hard reset");
    CHECK(!reset_rule(101, 100, 12, 10, 6, false, 0, &hard) && !hard, "FSR4's own rule is what it was");

    /* 2, 4, 6. the pairs */
    static const struct { uint32_t lw, lh, ow, oh, pw, ph, pool; } P[4] = {{1280, 720, 2560, 1440, 640, 360, 66},
                                                                           {1920, 1080, 2560, 1440, 960, 540, 74},
                                                                           {1280, 720, 3840, 2160, 640, 360, 136},
                                                                           {1920, 1080, 3840, 2160, 960, 540, 144}};
    int runs = 0, without_rcas = 0;
    for (int i = 0; i < 4; i++)
    {
        const f4_variant &V = f4_var_tab[F4_P5_AT + i];
        CHECK(V.lw == P[i].lw && V.lh == P[i].lh && V.ow == P[i].ow && V.oh == P[i].oh && V.family == 6, "row %d", i);
        const uint64_t need = f4_variant_pool_bytes(F4_P5_AT + i);
        CHECK(need == (uint64_t)P[i].pool << 20, "%s: a pool of %.1f MiB, not %u", V.name, (double)need / 1048576.0, P[i].pool);
        g_free = need + (80ull << 20);
        g_calls = 0, g_bad = -1;
        CHECK(build(F4_P5_AT + i), "%s builds: %s", V.name, g_failed.c_str());
        const int calls = g_calls;
        CHECK(g_f4.bytes == V.scratch && g_f4.pool_bytes == need, "%s: %.2f MiB made, %.2f counted", V.name,
              (double)g_f4.bytes / 1048576.0, V.scratch / 1048576.0);
        const uint8_t zero[16] = {};
        CHECK(!memcmp(g_mem[id(p5_live.mem[P5_STATE])].data(), zero, 16), "the exposure state starts at zero");
        CHECK(p5_live.rcas && g_log.find("5 pipelines,") != std::string::npos, "RCAS");
        blocks(V, P[i].pw, P[i].ph);
        printf("  %-20s prep %ux%u, %.2f MiB in a %u MiB pool, %d driver calls that can fail\n", V.name, P[i].pw, P[i].ph,
               (double)g_f4.bytes / 1048576.0, P[i].pool, calls);
        f4_variant_destroy();
        empty(V.name);
        /* no room: refused before anything is made */
        g_free = need + (80ull << 20) - 1u;
        CHECK(!build(F4_P5_AT + i) && g_failed == "NOT ENOUGH MEMORY", "one byte short: refused");
        empty("refused");
        g_free += 1u;
        /* and each call failing once */
        for (int b = 0; b < calls; b++, runs++)
        {
            g_calls = 0, g_bad = b;
            g_log.clear();
            const bool ok = build(F4_P5_AT + i);
            CHECK(g_calls > b, "call %d was not reached", b);
            if (ok) /* only RCAS may be missing: then Sharpness adds nothing and the chain runs */
            {
                ++without_rcas;
                CHECK(g_log.find("4 pipelines,") != std::string::npos, "LIVE counts only usable pipelines");
                CHECK(!p5_live.rcas, "call %d (%s) failed unnoticed", b, g_bad_what.c_str());
                g_bad = -1;
                g_sharp = 3;
                f4_key K = {};
                K.lw = V.lw, K.lh = V.lh, K.ow = V.ow, K.oh = V.oh;
                CHECK(f4_build_slot(9, K) && g_block.size() == 4 && !g_f4_slots[1].rcas, "four dispatches without RCAS");
                g_sharp = 0;
                f4_variant_destroy();
            }
            empty(g_bad_what.c_str());
        }
        g_bad = -1;
    }
    worker_switches();
    CHECK(without_rcas == 4 * 4, "%d chains without RCAS: its two layouts, module and pipeline, four pairs", without_rcas);
    if (!g_fail)
        printf("prism5_fsr31_test: PASS (5 shaders, 4 pairs, %d single failures, 0 bytes left)\n", runs);
    return g_fail != 0;
}
