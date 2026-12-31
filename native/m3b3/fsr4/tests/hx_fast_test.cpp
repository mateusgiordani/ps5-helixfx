// SPDX-License-Identifier: GPL-3.0-only
// Host test of HELIXSR E FAST with the user's own Model E packs and a stub driver that writes down every call
// (run_hx_fast_test.sh):
//   trace <packs> <file>: HELIXSR E, every pack: load, 40 blocks (jitter, resets), release - each driver call with its
//     arguments, each buffer's and UBO's bytes as a hash. The script compares the files of builds with and without E FAST
//     (and another tree's): the same bytes mean the same dispatches, descriptor sets, sizes and memory. In the E FAST
//     build every E FAST switch is on meanwhile.
//   check <packs>: E FAST itself -
//     Output 1440P: its driver calls are HELIXSR E's for the same pack, one for one;
//     Output 4K: the 1440p pack's dispatches with the network's output in the 2560x1440 image, then one filter (480x270
//     groups) or LS1's three dispatches; the four filters switch between blocks;
//   failures <packs>: the same, and every single failure (memory pool, image, buffer, sampler, layout, module, pipeline,
//     set, LS1's pack): the chain without the part that failed, or no chain; never a leak, LS1's memory given back.
//   -DHX_FAST_MENU: the menu's rows <-> switches <-> preset names, from menu.inc's lines.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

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

#ifdef HX_FAST_MENU
#include "menu_draw.h"
static int g_ival[IT_COUNT];
static std::set<std::string> g_flags;
static bool flag_on(const char *n) { return g_flags.count(n) != 0; }
static void flag_set(const char *n, bool on)
{
    if (on) g_flags.insert(n);
    else g_flags.erase(n);
}
static char text[4096];
#define flog(...) ((void)0)
#include "menu_part.inc"
#undef flog
static const mp_key *key(const char *n)
{
    for (const auto &k : MP_KEYS)
        if (!strcmp(k.key, n))
            return &k;
    printf("no preset key %s\n", n);
    exit(1);
}
int main()
{
    const mp_key *const up = key("upscaler"), *const ff = key("fast-finish"), *const hf = key("hybrid-finish");
    CHECK(ff->id == IT_HXE_FINISH && hf->id == IT_HXK_FINISH, "the rows of the finish keys");
    static_assert(MP_MAXNAMES >= MD_UPS_PICK);
    CHECK(!strcmp(up->names[UPS_FSR4FULL], "fsr4full") && !strcmp(up->names[UPS_HELIXSR], "helixsr") &&
              !strcmp(up->names[UPS_HELIXSR_FAST], "helixsr-fast") && !strcmp(up->names[UPS_HELIXSR_K], "helixsr-k") &&
              !strcmp(up->names[UPS_HELIXSR_K_HYBRID], "helixsr-k-hybrid"), "the upscalers' preset names");
    static const char *const names[] = {"catmull-rom", "lanczos2-ar", "jinc2-ar", "easu", "bilinear", "cr-sharp", "ls1"};
    static const char *const sw[] = {"", "hx-fast-finish-lanczos", "hx-fast-finish-jinc", "hx-fast-finish-easu", "hx-fast-finish-bilinear", "hx-fast-finish-cr-sharp", "hx-fast-ls1"};
    for (int i = 0; i < 7; ++i)
        CHECK(!strcmp(ff->names[i], names[i]), "fast-finish %d", i);
    CHECK(!ff->names[7], "no more finishes");
    read_switches();
    CHECK(g_ival[IT_UPSCALER] == UPS_OFF && g_ival[IT_HXE_FINISH] == 0 && g_ival[IT_HXK_FINISH] == 5,
          "no switch: CATMULL-ROM for E FAST, CR-SHARP for K HYBRID");
    g_flags = {"hxk-cr-sharp", "hxk-finish-lanczos"};
    read_switches();
    CHECK(g_ival[IT_HXK_FINISH] == 5, "short CR-SHARP alias wins over Lanczos");
    /* every pick through the switches and back; at most one E FAST finish switch; K HYBRID's finish apart */
    int n = 0;
    for (int ups = 0; ups < MD_UPS_PICK; ++ups)
        for (int f = 0; f < 7; ++f)
            for (int h = 0; h < 7; ++h, ++n)
            {
                g_ival[IT_UPSCALER] = ups, g_ival[IT_HXE_FINISH] = f, g_ival[IT_HXK_FINISH] = h;
                write_switches();
                CHECK(!flag_on("hxk-cr-sharp") && flag_on("hxk-finish-lanczos") == (h == 1) &&
                          flag_on("hxk-finish-cr-sharp") == (h == 5), "canonical K switches %d", h);
                int on = 0;
                for (int i = 1; i < 7; ++i)
                    on += flag_on(sw[i]);
                CHECK(on == (f != 0) && (!f || flag_on(sw[f])), "finish %d: its switch alone", f);
                CHECK(flag_on("upscaler-helixsr-fast") == (ups == UPS_HELIXSR_FAST) &&
                          flag_on("upscaler-helixsr") == (ups == UPS_HELIXSR), "switches of %d", ups);
                CHECK(flag_on("upscaler-taa") == (ups != UPS_OFF), "GAME TAA's machinery under %d", ups);
                g_ival[IT_UPSCALER] = g_ival[IT_HXE_FINISH] = g_ival[IT_HXK_FINISH] = -1;
                read_switches();
                CHECK(g_ival[IT_UPSCALER] == ups && g_ival[IT_HXE_FINISH] == f && g_ival[IT_HXK_FINISH] == h,
                      "round trip %d %d %d", ups, f, h);
            }
    g_flags = {"hx-fast-finish-cr-sharp", "hx-fast-finish-lanczos", "hxk-finish-cr-sharp", "hxk-finish-easu"};
    read_switches();
    CHECK(g_ival[IT_HXE_FINISH] == 5 && g_ival[IT_HXK_FINISH] == 5, "CR-SHARP wins spatial conflicts");
    g_flags.insert("hx-fast-finish-bilinear");
    g_flags.insert("hxk-finish-bilinear");
    read_switches();
    CHECK(g_ival[IT_HXE_FINISH] == 4 && g_ival[IT_HXK_FINISH] == 4, "Bilinear wins over CR-SHARP");
    g_flags.insert("hx-fast-ls1");
    g_flags.insert("hxk-ls1");
    read_switches();
    CHECK(g_ival[IT_HXE_FINISH] == 6 && g_ival[IT_HXK_FINISH] == 6, "LS1 wins");
    for (int v : {4, 5, 6})
    {
        g_ival[IT_HXE_FINISH] = g_ival[IT_HXK_FINISH] = v;
        mp_preset saved{}, parsed{};
        save_preset(saved);
        CHECK(mp_parse_text("test.ini", text, parsed) && parsed.v[IT_HXE_FINISH] == v && parsed.v[IT_HXK_FINISH] == v,
              "finish preset round trip %d", v);
    }
    /* several on (over FTP): the runtime's order, K HYBRID, K, E FAST, E */
    g_flags = {"upscaler-taa", "upscaler-helixsr", "upscaler-helixsr-fast"};
    read_switches();
    CHECK(g_ival[IT_UPSCALER] == UPS_HELIXSR_FAST, "E FAST before E");
    g_flags.insert("upscaler-helixsr-k");
    read_switches();
    CHECK(g_ival[IT_UPSCALER] == UPS_HELIXSR_K, "K before E FAST");
    if (!g_fail)
        printf("hx_fast_test menu: PASS (%d picks through the switches and back, preset names)\n", n);
    return g_fail != 0;
}
#else
#include <vulkan/vulkan.h>
#include "f4_stream.h"
#define G6_HELIXSR_BYOF 1
#define G6_HELIXSR_BYOF_ONLY 1
#define G6_HELIXSR_K_BYOF 0
#define G6_HX_STABILITY 0
#define G6_F4_EXTERNAL 0
#define F4_RING 8u
#define F4_KMAX 40
#define F4_PIPE_DF (F4_KMAX + 3)
#define F4_NW 0
#define HX_BYOF_PAIRS 6
#if G6_HX_FAST
#define HX_FAST_NVAR 6
#else
#define HX_FAST_NVAR 0
#endif
#define F4_NVAR (HX_BYOF_PAIRS + HX_FAST_NVAR)
static constexpr int F4_FSR4_NVAR = 0;
#if G6_HX_FAST
static constexpr int F4_FAST_AT = HX_BYOF_PAIRS;
#endif
typedef struct VmaAllocation_T *VmaAllocation;
typedef struct VmaAllocator_T *VmaAllocator;
typedef struct VmaPool_T *VmaPool;
struct f4_variant
{
    const char *name, *what;
    int family;
    uint32_t lw, lh, ow, oh, scratch;
    int nk;
};
static f4_variant f4_var_tab[F4_NVAR];
static struct { uint32_t bytes; } f4_w_tab[1];
static bool f4_w_used(const f4_variant &, int) { return false; }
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
    VkSampler samp;
    VmaPool pool;
    uint64_t pool_bytes, bytes;
    int step, var;
} g_f4;
struct f4_slot
{
    uint32_t hx_phase;
    bool hx_df;
};
static uint64_t g_f4_use;
static std::string g_log, g_trace, g_failed;
#define F4L(...)                                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        char b_[512];                                                                                                  \
        snprintf(b_, sizeof(b_), __VA_ARGS__);                                                                         \
        g_log += b_;                                                                                                   \
    } while (0)
static void T(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static bool g_tracing = true; /* off where only the result counts: the failure runs */
static void T(const char *fmt, ...)
{
    if (!g_tracing)
        return;
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    g_trace += b;
    g_trace += '\n';
}
static unsigned long long fnv(const void *p, size_t n)
{
    unsigned long long h = 14695981039346656037ull;
    if (!g_tracing)
        return 0;
    for (size_t i = 0; i < n; ++i)
        h = (h ^ static_cast<const uint8_t *>(p)[i]) * 1099511628211ull;
    return h;
}
template <class H> static unsigned long long id(H h) { return (unsigned long long)(uintptr_t)h; }

/* ---- the driver: a handle is a number, given in order, from the same start at each load ---- */
enum { K_IMAGE, K_BUFFER, K_SAMPLER, K_LAYOUT, K_MODULE, K_PIPE, K_SET, K_MAP, K_COUNT };
static const char *const K_NAMES[K_COUNT] = {"image", "buffer", "sampler", "layout", "module", "pipeline", "set", "map"};
static int g_n[K_COUNT], g_bad[K_COUNT]; /* the calls so far; the one that fails, -1 none */
static bool fails(int k) { return g_n[k]++ == g_bad[k]; }
static std::set<uint64_t> g_live;
static uint64_t g_next;
template <class H> static H mk()
{
    g_live.insert(++g_next);
    return (H)(uintptr_t)g_next;
}
template <class H> static void gone(H h) { CHECK(g_live.erase(id(h)) == 1, "destroyed twice or never made: %llx", id(h)); }
static std::map<uint64_t, std::vector<uint8_t>> g_mem;
static std::map<uint64_t, std::string> g_what; /* a finish pipeline's generator tag */
static uint64_t g_budget, g_need;              /* the largest memory pool there is room for; the last one asked for */

static bool f4_image(uint32_t w, uint32_t h, VkFormat fmt, bool storage, bool sampled, VkImage *img, VmaAllocation *a,
                     VkImageView *view, const char *, VmaPool = VK_NULL_HANDLE, bool inside = false, bool = true,
                     VkImageUsageFlags = 0)
{
    const uint64_t texel = fmt == VK_FORMAT_R32G32B32A32_SFLOAT   ? 16u
                           : fmt == VK_FORMAT_R16G16B16A16_SFLOAT ? 8u
                           : fmt == VK_FORMAT_R16_SFLOAT          ? 2u
                                                                  : 4u;
    const uint64_t n = w * texel * h;
    if (fails(K_IMAGE) || g_f4.bytes + n > g_f4.pool_bytes)
    {
        *img = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *view = VK_NULL_HANDLE;
        return false;
    }
    *img = mk<VkImage>(), *a = mk<VmaAllocation>(), *view = mk<VkImageView>();
    g_f4.bytes += n;
    g_mem[id(*a)].assign(64, 0xcd);
    T("image %llx view %llx %ux%u fmt %d %d%d inside %d", id(*img), id(*view), w, h, (int)fmt, storage, sampled, inside);
    return true;
}
static bool f4_buffer(uint32_t bytes, VkBufferUsageFlags usage, VkBuffer *b, VmaAllocation *a, void **map, const char *,
                      bool inside = false)
{
    if (fails(K_BUFFER) || g_f4.bytes + bytes > g_f4.pool_bytes)
    {
        *b = VK_NULL_HANDLE, *a = VK_NULL_HANDLE, *map = nullptr;
        return false;
    }
    *b = mk<VkBuffer>(), *a = mk<VmaAllocation>();
    g_f4.bytes += bytes;
    auto &m = g_mem[id(*a)];
    m.assign(bytes, 0xcd);
    *map = m.data();
    T("buffer %llx %u usage %x inside %d", id(*b), bytes, (unsigned)usage, inside);
    return true;
}
static VkResult vmaMapMemory(VmaAllocator, VmaAllocation a, void **p)
{
    if (fails(K_MAP))
        return VK_ERROR_MEMORY_MAP_FAILED;
    *p = g_mem[id(a)].data();
    return VK_SUCCESS;
}
static void vmaUnmapMemory(VmaAllocator, VmaAllocation) {}
static void vmaDestroyImage(VmaAllocator, VkImage i, VmaAllocation a) { gone(i), gone(a), g_mem.erase(id(a)); }
static void vmaDestroyBuffer(VmaAllocator, VkBuffer b, VmaAllocation a) { gone(b), gone(a), g_mem.erase(id(a)); }
static void ps5vk_flush_cpu_cache(const void *p, size_t n) { T("flush %zu bytes %016llx", n, fnv(p, n)); }

struct Dispatch
{
    uint64_t pipe, set;
    uint32_t x, y, z;
};
static std::vector<Dispatch> g_block;                          /* the block being recorded */
static uint64_t g_pipe, g_set;                                 /* bound */
static uint32_t g_tag;                                         /* the generator word of the last module */
static std::map<uint64_t, std::map<uint32_t, uint64_t>> g_sets; /* set: binding * 64 + element, its view */
extern "C" {
void vkGetImageMemoryRequirements(VkDevice, VkImage, VkMemoryRequirements *r) { *r = {}, r->size = 64; }
void vkDestroyImageView(VkDevice, VkImageView v, const VkAllocationCallbacks *) { gone(v); }
/* a create that fails leaves its handle as it was: undefined for the caller */
VkResult vkCreateSampler(VkDevice, const VkSamplerCreateInfo *i, const VkAllocationCallbacks *, VkSampler *s)
{
    if (fails(K_SAMPLER))
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    *s = mk<VkSampler>();
    T("sampler %llx mag %d min %d address %d", id(*s), (int)i->magFilter, (int)i->minFilter, (int)i->addressModeU);
    return VK_SUCCESS;
}
void vkDestroySampler(VkDevice, VkSampler s, const VkAllocationCallbacks *) { gone(s); }
VkResult vkCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo *, const VkAllocationCallbacks *,
                                     VkDescriptorSetLayout *l)
{
    if (fails(K_LAYOUT))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *l = mk<VkDescriptorSetLayout>();
    return VK_SUCCESS;
}
void vkDestroyDescriptorSetLayout(VkDevice, VkDescriptorSetLayout l, const VkAllocationCallbacks *) { gone(l); }
VkResult vkCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo *, const VkAllocationCallbacks *,
                                VkPipelineLayout *l)
{
    if (fails(K_LAYOUT))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *l = mk<VkPipelineLayout>();
    return VK_SUCCESS;
}
void vkDestroyPipelineLayout(VkDevice, VkPipelineLayout l, const VkAllocationCallbacks *) { gone(l); }
VkResult vkCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo *i, const VkAllocationCallbacks *, VkShaderModule *m)
{
    if (fails(K_MODULE))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    CHECK(i->pCode[0] == 0x07230203u, "SPIR-V");
    g_tag = i->pCode[2];
    *m = mk<VkShaderModule>();
    return VK_SUCCESS;
}
void vkDestroyShaderModule(VkDevice, VkShaderModule m, const VkAllocationCallbacks *) { gone(m); }
VkResult vkCreateComputePipelines(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *,
                                  const VkAllocationCallbacks *, VkPipeline *p)
{
    if (fails(K_PIPE))
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    *p = mk<VkPipeline>();
    g_what[id(*p)] = g_tag == 0x4832u ? "wave32" : "wave64";
    return VK_SUCCESS;
}
void vkDestroyPipeline(VkDevice, VkPipeline p, const VkAllocationCallbacks *) { gone(p); }
VkResult vkAllocateDescriptorSets(VkDevice, const VkDescriptorSetAllocateInfo *ai, VkDescriptorSet *s)
{
    if (fails(K_SET))
        return VK_ERROR_OUT_OF_POOL_MEMORY;
    *s = (VkDescriptorSet)(uintptr_t)++g_next; /* sets go back with the pool: not in g_live */
    T("set %llx layout %llx", id(*s), id(ai->pSetLayouts[0]));
    return VK_SUCCESS;
}
void vkUpdateDescriptorSets(VkDevice, uint32_t n, const VkWriteDescriptorSet *w, uint32_t, const VkCopyDescriptorSet *)
{
    for (uint32_t i = 0; i < n; ++i)
        if (const VkDescriptorBufferInfo *const b = w[i].pBufferInfo)
            T("write %llx %u.%u type %d buffer %llx at %llu, %llu", id(w[i].dstSet), w[i].dstBinding, w[i].dstArrayElement,
              (int)w[i].descriptorType, id(b->buffer), (unsigned long long)b->offset, (unsigned long long)b->range);
        else
        {
            const VkDescriptorImageInfo &m = *w[i].pImageInfo;
            T("write %llx %u.%u type %d view %llx sampler %llx", id(w[i].dstSet), w[i].dstBinding, w[i].dstArrayElement,
              (int)w[i].descriptorType, id(m.imageView), id(m.sampler));
            g_sets[id(w[i].dstSet)][w[i].dstBinding * 64u + w[i].dstArrayElement] = id(m.imageView);
        }
}
void vkCmdBindPipeline(VkCommandBuffer, VkPipelineBindPoint, VkPipeline p) { g_pipe = id(p); }
void vkCmdBindDescriptorSets(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout, uint32_t, uint32_t,
                             const VkDescriptorSet *s, uint32_t, const uint32_t *)
{
    g_set = id(*s);
}
void vkCmdPushConstants(VkCommandBuffer, VkPipelineLayout, VkShaderStageFlags, uint32_t, uint32_t n, const void *p)
{
    T("push %u bytes %016llx", n, fnv(p, n));
}
void vkCmdDispatch(VkCommandBuffer, uint32_t x, uint32_t y, uint32_t z)
{
    CHECK(g_pipe && g_set, "a dispatch without a pipeline or a set");
    g_block.push_back({g_pipe, g_set, x, y, z});
    T("dispatch %llx set %llx %u %u %u", (unsigned long long)g_pipe, (unsigned long long)g_set, x, y, z);
}
}
/* what the compiles touch */
static uint64_t tsc() { return 0; }
#define TSC_NS(a, b) ((b) - (a))
static uint64_t f4_ns() { return 0; }
struct f4sc_counts { uint64_t hits, bad, store_failed, stored; };
[[maybe_unused]] static f4sc_counts f4sc_n;
[[maybe_unused]] static int f4sc_scope, g_drv_quiet;
[[maybe_unused]] static bool g_f4_drv_dbg;
[[maybe_unused]] static char f4sc_dir[4];
static struct { uint64_t compile_ns, read_ns, memory_ns; int kernels; } g_f4_load;
static void lsfg_heap_scope(int) {}
static void lsfg_heap_arena_stats(size_t *, size_t *, size_t *, size_t *, unsigned long long *, unsigned long long *) {}
static void lsfg_heap_arena_misses(unsigned long long *, size_t *) {}
static std::set<std::string> g_sw;
static bool sw_on(const char *p) { return g_sw.count(p) != 0; }

#include "families.inc"
#include "helixsr_byof.inc"
static void f4_variant_fail(const char *why, bool = false, bool = false) { g_failed = why; }
static bool f4_pipeline(int k, const char *, const uint32_t *spv, uint32_t words, const void *, uint32_t)
{
    if (fails(K_PIPE))
        return false;
    g_f4.dsl[k] = mk<VkDescriptorSetLayout>(), g_f4.pl[k] = mk<VkPipelineLayout>(), g_f4.pipe[k] = mk<VkPipeline>();
    T("compile %d: %u words %016llx", k, words, fnv(spv, words * 4u));
    return true;
}
static bool f4_pool_ensure_need(int, uint64_t need)
{
    g_need = need;
    if (need > g_budget)
        return false;
    g_f4.pool = (VmaPool)(uintptr_t)7;
    g_f4.pool_bytes = need;
    T("pool %llu", (unsigned long long)need);
    return true;
}
#include "steps.inc"

static void release()
{
    hx_byof_release();
    for (uint32_t i = 0; i < F4_RING; ++i)
    {
        if (g_f4.ubo[i])
            vmaDestroyBuffer(g_f4.va, g_f4.ubo[i], g_f4.ubo_a[i]);
        g_f4.ubo[i] = VK_NULL_HANDLE, g_f4.ubo_a[i] = VK_NULL_HANDLE, g_f4.ubo_map[i] = nullptr;
    }
    for (int k = 0; k < F4_KMAX; ++k)
    {
        if (g_f4.pipe[k])
            gone(g_f4.pipe[k]), gone(g_f4.pl[k]), gone(g_f4.dsl[k]);
        g_f4.pipe[k] = VK_NULL_HANDLE, g_f4.pl[k] = VK_NULL_HANDLE, g_f4.dsl[k] = VK_NULL_HANDLE;
    }
    CHECK(g_live.empty() && g_mem.empty(), "left after the release: %zu handles, %zu allocations", g_live.size(), g_mem.size());
    g_live.clear(), g_mem.clear();
}
static void no_faults()
{
    for (int &b : g_bad)
        b = -1;
}
static bool build(int v)
{
    g_trace.clear(), g_log.clear(), g_failed.clear(), g_what.clear(), g_sets.clear();
    g_next = 0x1000, g_need = 0;
    for (int &n : g_n)
        n = 0;
    g_f4.pool = VK_NULL_HANDLE, g_f4.pool_bytes = g_f4.bytes = 0;
    g_f4.step = 0, g_f4.var = v, g_f4_use = 5;
#if G6_HX_DF
    hx_df_rt_last = 0;
#endif
    const int steps = f4_build_steps(f4_var_tab[v]);
    int calls = 0;
    while (g_f4.step < steps && g_failed.empty() && calls++ < 200)
        f4_build_step();
    CHECK(calls < 200, "row %d: the build ends", v);
    return g_failed.empty();
}
/* block `seq` (the first is 5): recorded ahead, its constants as it goes in */
static uint32_t g_rnd;
static float noise()
{
    g_rnd = g_rnd * 1664525u + 1013904223u;
    return (float)(g_rnd >> 16) / 65536.f - .5f;
}
static void block(uint64_t seq)
{
    if (seq == 5)
        g_rnd = 1;
    f4_slot s = {};
    g_block.clear();
    const int n = hx_byof_record_slot(VK_NULL_HANDLE, seq, s);
    CHECK(n == (int)g_block.size(), "the count of a block's dispatches: %d, %zu", n, g_block.size());
    uint8_t *const u = static_cast<uint8_t *>(g_f4.ubo_map[seq % F4_RING]);
    const bool reset = seq == 5 || seq % 17 == 0;
    const float jx = noise(), jy = noise(), px = noise(), py = noise();
#if G6_HX_DF
    if (s.hx_df)
        hx_df_patch(u, reset);
#endif
    hx_byof_patch_ubo(u, s.hx_phase, jx, jy, px, py, reset);
}
static std::string run_trace(int v)
{
    CHECK(build(v), "row %d: %s", v, g_failed.c_str());
    for (uint64_t q = 5; q < 45; ++q)
        block(q);
    std::string t = g_trace;
    release();
    return t;
}
static void setup(const char *dir)
{
    snprintf(HX_BYOF_DIR, sizeof(HX_BYOF_DIR), "%s", dir);
    g_f4.dev = (VkDevice)(uintptr_t)1, g_f4.va = (VmaAllocator)(uintptr_t)2, g_f4.dpool = (VkDescriptorPool)(uintptr_t)3;
    g_f4.samp = (VkSampler)(uintptr_t)4;
    for (int i = 0; i < 4; ++i)
        g_f4.dview[i] = (VkImageView)(uintptr_t)(0x100 + i);
    g_f4.dsl[F4_PIPE_DF] = (VkDescriptorSetLayout)(uintptr_t)0x200;
    g_f4.pl[F4_PIPE_DF] = (VkPipelineLayout)(uintptr_t)0x201;
    g_f4.pipe[F4_PIPE_DF] = (VkPipeline)(uintptr_t)0x202;
#if G6_HX_DF
    hx_df_ready = true;
#endif
    g_budget = 1ull << 40;
    no_faults();
}
static int trace_main(const char *dir, const char *file)
{
    setup(dir);
    std::string all;
    for (int df = 0; df < 2; ++df)
    {
#if G6_HX_FAST /* on for E FAST, nothing to HELIXSR E */
        g_sw = {HX_FAST_FLAG,      HX_FAST_LANCZOS_FLAG, HX_FAST_JINC_FLAG,
                HX_FAST_EASU_FLAG, HX_FAST_SHARP_FLAG, HX_FAST_LS1_FLAG,     HXK_LS1_PACK};
#endif
        if (df)
            g_sw.insert("/data/ps5-fg-hx-df-high");
        hx_byof_init_variants();
        int rows = 0;
        for (int v = 0; v < HX_BYOF_PAIRS; ++v)
            if (f4_var_tab[v].scratch)
            {
                char head[160];
                snprintf(head, sizeof(head), "== %s, dark-spot fix %s: family %d, %d steps, pool %llu\n", f4_var_tab[v].name,
                         df ? "HIGH" : "OFF", f4_var_tab[v].family, f4_build_steps(f4_var_tab[v]),
                         (unsigned long long)f4_variant_pool_bytes(v));
                all += head;
                all += run_trace(v);
                ++rows;
            }
        CHECK(rows, "no pack in %s", dir);
    }
    FILE *const f = fopen(file, "wb");
    if (!f || fwrite(all.data(), 1, all.size(), f) != all.size() || fclose(f))
        return 2;
    return g_fail != 0;
}
#if G6_HX_FAST
static void pick(const char *finish)
{
    for (const char *s : {HX_FAST_LANCZOS_FLAG, HX_FAST_JINC_FLAG, HX_FAST_EASU_FLAG, HX_FAST_BILINEAR_FLAG, HX_FAST_SHARP_FLAG, HX_FAST_LS1_FLAG})
        g_sw.erase(s);
    if (finish)
        g_sw.insert(finish);
}
/* the finish of the block just recorded, after `net` dispatches */
static void finish_is(int net, int kind, int row)
{
    const hx_finish &F = hx_live.fin;
    CHECK((int)g_block.size() == net + (kind == HX_FIN_LS1 ? 3 : 1), "row %d, %s: %zu dispatches over %d", row,
          HX_FIN_NAMES[kind], g_block.size(), net);
    if (kind == HX_FIN_LS1)
    {
        const uint32_t g[3][2] = {{320, 180}, {160, 90}, {480, 270}};
        for (int i = 0; i < 3; ++i)
        {
            const Dispatch &d = g_block[net + i];
            CHECK(d.pipe == id(F.ls1_pass[i].pipe) && d.x == g[i][0] && d.y == g[i][1] && d.z == 1, "LS1 pass %d", i);
        }
        return;
    }
    if (kind == HX_FIN_BILINEAR) kind = HX_FIN_CATMULL_ROM;
    const Dispatch &d = g_block.back();
    CHECK(d.pipe == id(F.spatial[kind].pipe) && d.set == id(F.spatial[kind].set) && d.x == 480 && d.y == 270 && d.z == 1,
          "row %d: %s", row, HX_FIN_NAMES[kind]);
    auto &view = g_sets[d.set];
    CHECK(view[0] == id(F.mid_view) && view[64] == id(g_f4.dview[3]), "from the 1440p image to the game's output");
}
static int g_faults, g_blocks;
static bool g_every_failure;
static const char *const FLAGS[HX_FIN_COUNT] = {HX_FAST_EASU_FLAG, HX_FAST_LANCZOS_FLAG, nullptr, HX_FAST_JINC_FLAG,
                                                HX_FAST_SHARP_FLAG, HX_FAST_LS1_FLAG, HX_FAST_BILINEAR_FLAG};
/* one input size: E's row e, E FAST's rows q (Output 1440P) and k (Output 4K) */
static void check_size(int e, int q, int k)
{
    const f4_variant &E = f4_var_tab[e], &Q = f4_var_tab[q], &U = f4_var_tab[k];
    const uint32_t mid = HXK_MID_BYTES, ls1 = HXK_LS1_BYTES;
    /* Output 1440P: HELIXSR E's own calls, whatever the finish picked */
    const std::string own = run_trace(e);
    for (const char *f : FLAGS)
    {
        g_sw.insert(HXK_LS1_PACK);
        pick(f);
        hx_byof_init_variants();
        CHECK(Q.scratch == E.scratch && Q.nk == E.nk, "the same memory");
        CHECK(run_trace(q) == own, "%s: not HELIXSR E's driver calls", Q.name);
    }
    /* Output 4K, the filters: picked between blocks, after the network's own dispatches */
    g_sw.erase(HXK_LS1_PACK);
    pick(nullptr);
    hx_byof_init_variants();
    CHECK(U.scratch == E.scratch + mid && U.nk == E.nk + 1, "the 1440p image's memory");
    CHECK(build(e), "HELIXSR E: %s", g_failed.c_str());
    std::vector<std::vector<Dispatch>> net;
    for (uint64_t s = 5; s < 30; ++s)
        block(s), net.push_back(g_block);
    const uint64_t e_need = g_need;
    release();
    CHECK(build(k), "%s: %s", U.name, g_failed.c_str());
    CHECK(g_need >= e_need + mid - (2u << 20) && g_need <= e_need + mid + (2u << 20), "pool %llu over %llu",
          (unsigned long long)g_need, (unsigned long long)e_need);
    CHECK(g_log.find("E FAST finish: Catmull-Rom") != std::string::npos, "the default, said");
    for (int kind = 0; kind < HX_SPATIAL; ++kind)
        CHECK(g_what[id(hx_live.fin.spatial[kind].pipe)] == (hx_live.fin.wave32 ? "wave32" : "wave64"), "tagged as the pack");
    int to_mid = 0;
    for (const auto &s : g_sets)
        for (const auto &w : s.second)
            to_mid += w.second == id(hx_live.fin.mid_view);
    CHECK(to_mid > HX_SPATIAL, "the network writes the 1440p image");
    for (uint64_t s = 5; s < 30; ++s, ++g_blocks)
    {
        const int kind = s % 6 == 0 ? (int)HX_FIN_BILINEAR : (int)((s * 7 + 2) % HX_SPATIAL);
        pick(FLAGS[kind]);
        hx_fast_poll();
        block(s);
        const auto &n = net[s - 5];
        finish_is((int)n.size(), kind, k);
        for (size_t j = 0; j < n.size() && j < g_block.size(); ++j)
        {
            CHECK(g_block[j].x == n[j].x && g_block[j].y == n[j].y && g_block[j].z == n[j].z, "the network's dispatch %zu", j);
            for (const auto &w : g_sets[g_block[j].set])
                CHECK(w.second != id(g_f4.dview[3]), "the network must not write the game's 4K output");
        }
    }
    release();
    /* LS1 */
    g_sw.insert(HXK_LS1_PACK);
    pick(HX_FAST_LS1_FLAG);
    hx_byof_init_variants();
    CHECK(U.scratch == E.scratch + mid + ls1, "LS1's memory in the row");
    CHECK(build(k) && hx_live.fin.ls1 && hx_fast_ls1_menu() == 1, "with LS1");
    for (uint64_t s = 5; s < 30; ++s, ++g_blocks)
        block(s), finish_is((int)net[s - 5].size(), HX_FIN_LS1, k);
    release();
    /* the dispatches before the finish in a first block: the dark-spot fix may have given way (its images, its room) */
    const auto before = [&] {
        int n = (int)net[0].size();
#if G6_HX_DF
        if (hx_df_pair(Q.lw, Q.lh, Q.ow, Q.oh) && !hx_live.df_on)
            --n;
#endif
        return n;
    };
    /* LS1 refused by its pack, by its reader, by the memory: Catmull-Rom, and the menu says so */
    const auto refused = [&](const char *what) {
        const hx_finish &F = hx_live.fin;
        CHECK(g_failed.empty() && !F.ls1 && !F.ls1_img[0] && !F.ls1_cb && !F.ls1_charge, "%s: LS1 gone", what);
        block(5);
        finish_is(before(), HX_FIN_CATMULL_ROM, k);
        CHECK(hx_fast_ls1_menu() == 2 && U.scratch == E.scratch + mid, "%s: said on the row, its memory given back", what);
        release();
    };
    g_ls1_good = false;
    hx_byof_init_variants(), build(k), refused("a damaged pack");
    g_ls1_good = true;
    hx_byof_init_variants();
    g_ls1_loads = false;
    build(k), refused("a pack replaced");
    g_ls1_loads = true;
    hx_byof_init_variants();
    g_budget = f4_variant_pool_bytes(k) - 1;
    build(k), refused("no room in VRAM");
    g_budget = 1ull << 40;
    /* each single failure with LS1 picked: a chain without the part that failed, or none; nothing left either way */
    g_tracing = false;
    for (int f = 0; g_every_failure && f < K_COUNT; ++f)
        for (int at = 0;; ++at, ++g_faults)
        {
            hx_byof_init_variants();
            no_faults();
            g_bad[f] = at;
            const bool ok = build(k), hit = g_n[f] > at;
            no_faults();
            if (ok)
            {
                const hx_finish &F = hx_live.fin;
                CHECK(F.on && F.mid_view && F.spatial[HX_FIN_CATMULL_ROM].pipe, "%s %d: whole", K_NAMES[f], at);
                block(5);
                finish_is(before(), F.ls1 ? HX_FIN_LS1 : HX_FIN_CATMULL_ROM, k);
                if (!F.ls1)
                    CHECK(hx_fast_ls1_menu() == 2 && U.scratch == E.scratch + mid, "%s %d: LS1 off is said", K_NAMES[f], at);
                for (int kind = 0; !F.ls1 && kind < HX_SPATIAL; ++kind) /* a filter that is missing: the default runs */
                {
                    __atomic_store_n(&hx_fast_finish, kind, __ATOMIC_RELEASE);
                    block(6);
                    const int runs = F.spatial[kind].pipe ? kind : (int)HX_FIN_CATMULL_ROM;
                    CHECK(g_block.back().pipe == id(F.spatial[runs].pipe), "%s %d: %s", K_NAMES[f], at, HX_FIN_NAMES[kind]);
                }
            }
            release();
            if (!hit)
                break;
        }
    g_tracing = true;
    g_budget = 1; /* no room at all */
    CHECK(!build(k) && g_failed == "NOT ENOUGH MEMORY", "no room: GAME TAA shows");
    release();
    g_budget = 1ull << 40;
    pick(nullptr);
    hx_byof_init_variants();
    CHECK(run_trace(e) == own, "HELIXSR E after it all: the same calls");
}
static int check_main(const char *dir)
{
    setup(dir);
    static const int order[3] = {1, 0, 2}; /* 720p, 1080p, 1440p: their packs in g_hx_pairs */
    g_sw = {HX_FAST_FLAG};
    hx_byof_init_variants();
    unsigned mask = 0;
    for (int i = 0; i < 3; ++i)
        mask |= g_hx_pairs[order[i]].present ? 1u << i : 0u;
    CHECK(hx_fast_input_mask() == mask && mask, "the 1440p packs: %u", mask);
    for (int i = 0; i < 3; ++i)
    {
        const int e = order[i], q = F4_FAST_AT + i, k = q + 3;
        const f4_variant &E = f4_var_tab[e], &Q = f4_var_tab[q], &U = f4_var_tab[k];
        CHECK(Q.family == 5 && U.family == 5 && E.family == 2 && f4_e_pair(q) == e && f4_e_pair(k) == e, "families");
        CHECK(Q.lw == E.lw && Q.lh == E.lh && Q.ow == 2560 && Q.oh == 1440, "%s: sizes", Q.name);
        CHECK(U.lw == E.lw && U.lh == E.lh && U.ow == 3840 && U.oh == 2160, "%s: sizes", U.name);
        if (mask >> i & 1)
            check_size(e, q, k);
        else
            CHECK(!Q.scratch && !U.scratch, "no pack, no row");
    }
    CHECK(!hx_fast_changed(3) && !hx_fast_changed(5), "E FAST's LS1 rebuilds no other upscaler");
    if (!g_fail)
        printf("  E FAST (dark-spot fix %s): PASS, 1440P = HELIXSR E call for call, %d blocks at 4K, %d single failures, 0 leaks\n",
               G6_HX_DF ? "built" : "not built", g_blocks, g_faults);
    return g_fail != 0;
}
#endif
int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "trace"))
        return trace_main(argv[2], argv[3]);
#if G6_HX_FAST
    if (argc == 3 && (!strcmp(argv[1], "check") || !strcmp(argv[1], "failures")))
    {
        g_every_failure = argv[1][0] == 'f';
        return check_main(argv[2]);
    }
#endif
    return 2;
}
#endif
