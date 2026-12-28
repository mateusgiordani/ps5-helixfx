// SPDX-License-Identifier: GPL-3.0-only
// Bring-Your-Own-File (BYOF) HelixSR Model K runtime integration for ViceFX F4.
// Loads user-supplied HXPS5K01 bundles from /data/helixsr/model-k-*.hxbin.
// Zero model weights or NVIDIA/HelixSR shaders are embedded in this source or the compiled ELF.
#pragma once
#include "helixsr_k_byof.inc"
#include "hxk_par_copy_spv.h"
#include "hxk_easu_spv.h"
#include "hxk_ls1_spv.h"
#include "hxk_spatial_spv.h"
#include "ls1_byof.h"

#define HXK_NATIVE_4K_FLAG "/data/ps5-fg-hxk-native-4k"
#define HXK_HYBRID_FLAG "/data/ps5-fg-upscaler-helixsr-k-hybrid"
static constexpr int HXK_PIPE_EASU = 34;
static bool hxk_native_4k;
static uint32_t hxk_hybrid_bytes[2]; // physical rows 0 and 1

/* Hybrid's 1440p to 4K finish, the menu's Hybrid finish row (menu.inc writes one switch at the most, no switch: EASU).
 * The first four read the same 1440p image and need no memory of their own: a Hybrid chain has all four pipelines, and a
 * pick runs from the next block that is built. LS1 needs 42 MiB more, so going to it or leaving it drains and rebuilds
 * the chain. Row order, MD_IT[IT_HXK_FINISH] (menu_draw.h). */
enum HxkHybridFinish
{
    HXK_FIN_EASU,
    HXK_FIN_LANCZOS2_AR,
    HXK_FIN_CATMULL_ROM,
    HXK_FIN_JINC2_AR,
    HXK_FIN_LS1,
    HXK_FIN_COUNT
};
static constexpr int HXK_SPATIAL = HXK_FIN_LS1 - 1; /* hxk_spatial_spv.h's: LANCZOS2_AR .. JINC2_AR */
static const char *const HXK_FIN_NAMES[HXK_FIN_COUNT] = {"EASU", "Lanczos2-AR", "Catmull-Rom", "Jinc2-AR", "LS1"};
#define HXK_FIN_LANCZOS_FLAG "/data/ps5-fg-hxk-finish-lanczos"
#define HXK_FIN_CATMULL_FLAG "/data/ps5-fg-hxk-finish-catmull"
#define HXK_FIN_JINC_FLAG "/data/ps5-fg-hxk-finish-jinc"
static int hxk_finish; /* HXK_FIN_*, what is picked: atomic, f4_poll writes it and the recorder reads it a block */

/* LS1 Performance runs only with its switch and the user's own HXLS1001 pack (tools/helixsr-byof/pack_ls1.py). Any
 * problem on the way logs its reason and leaves EASU, and so does taking the pack away. A changed pack is read when LS1
 * is picked again, or at the next launch. */
#define HXK_LS1_FLAG "/data/ps5-fg-hxk-ls1"
#define HXK_LS1_PACK "/data/ps5-lsfg/ls1.pack"
static int hxk_ls1, hxk_requested_ls1; /* 0 EASU, else 1 + sharpness */
static bool hxk_ls1_ready;             /* the pack was good and its memory is part of hxk_hybrid_bytes */
static int hxk_ls1_pick(void)
{
    static const char *const sharp[ls1::SHARPNESS] = {HXK_LS1_FLAG "-sharp0", HXK_LS1_FLAG "-sharp1", HXK_LS1_FLAG "-sharp2",
                                                      HXK_LS1_FLAG "-sharp3", HXK_LS1_FLAG "-sharp4"};
    if (!sw_on(HXK_LS1_FLAG) || !sw_on(HXK_LS1_PACK))
        return 0;
    for (int i = 0; i < (int)ls1::SHARPNESS; i++)
        if (sw_on(sharp[i]))
            return i + 1;
    return 3;
}
/* LS1's switch wins over the others, as before there were any */
static int hxk_finish_pick(void)
{
    if (sw_on(HXK_LS1_FLAG))
        return hxk_ls1_pick() ? HXK_FIN_LS1 : HXK_FIN_EASU;
    return sw_on(HXK_FIN_LANCZOS_FLAG)   ? HXK_FIN_LANCZOS2_AR
           : sw_on(HXK_FIN_CATMULL_FLAG) ? HXK_FIN_CATMULL_ROM
           : sw_on(HXK_FIN_JINC_FLAG)    ? HXK_FIN_JINC2_AR
                                         : HXK_FIN_EASU;
}
/* f4_defer, then f4_poll */
static void hxk_finish_poll(void)
{
    hxk_requested_ls1 = hxk_ls1_pick();
    const int f = hxk_finish_pick();
    if (f == __atomic_load_n(&hxk_finish, __ATOMIC_ACQUIRE))
        return;
    __atomic_store_n(&hxk_finish, f, __ATOMIC_RELEASE);
    F4L("K Hybrid finish: %s picked\n", HXK_FIN_NAMES[f]);
    flog("/data/ps5-framegen-logs/ps5-worker.txt", "fsr4: K Hybrid finish: %s picked\n", HXK_FIN_NAMES[f]);
}
/* for the menu (menu.inc): 0 no pack, 1 the pack is there, 2 and LS1 was picked and applied, but EASU runs in its place */
static int hxk_ls1_menu(void)
{
    if (!sw_on(HXK_LS1_PACK))
        return 0;
    const int want = __atomic_load_n(&hxk_requested_ls1, __ATOMIC_ACQUIRE);
    return want && want == __atomic_load_n(&hxk_ls1, __ATOMIC_ACQUIRE) &&
           !__atomic_load_n(&hxk_ls1_ready, __ATOMIC_ACQUIRE) ? 2 : 1;
}

#define HXK_BYOF_FLAG "/data/ps5-fg-upscaler-helixsr-k"
static constexpr int HXK_BYOF_PAIRS = 6;
#define HXK_PIPE_PAR 33
#define HXK_DUMP_FLAG "/data/ps5-fg-hxk-dump" /* diagnostic: one stop, the network's memory written, then removed */
#define HXK_DUMP_FILE "/data/ps5-framegen-logs/hxk-dump.bin"

struct HxkByofPair
{
    const char *name;
    const char *what;
    uint32_t lw, lh, ow, oh;
    bool present;
    bool wave32;
    uint32_t vram_bytes;
    uint32_t n_pipes;
};

static HxkByofPair g_hxk_pairs[HXK_BYOF_PAIRS] = {
    {"HXK_1440p", "720p -> 1440p (BYOF)", 1280, 720, 2560, 1440, false, false, 0, 34},
    {"HXK_1080_1440", "1080p -> 1440p (BYOF)", 1920, 1080, 2560, 1440, false, false, 0, 34},
    {"HXK_1440_1440", "1440p -> 1440p (BYOF)", 2560, 1440, 2560, 1440, false, false, 0, 34},
    {"HXK_720_2160", "720p -> 2160p (BYOF)", 1280, 720, 3840, 2160, false, false, 0, 34},
    {"HXK_1080_2160", "1080p -> 2160p (BYOF)", 1920, 1080, 3840, 2160, false, false, 0, 34},
    {"HXK_1440_2160", "1440p -> 2160p (BYOF)", 2560, 1440, 3840, 2160, false, false, 0, 34},
};

#define HXK_RG16_FLAG "/data/ps5-fg-hxk-rg16f"
static bool hxk_rg16, hxk_requested_rg16;
/* Diagnostic: images 82..86 (4K and 8K histories, feature image) as 64 KiB tiles, for an A/B/A against rows. ps5vk
 * tiles an image only when it may be a colour attachment. The exposure pair and Hybrid's middle image stay linear. */
#define HXK_TILED_FLAG "/data/ps5-fg-hxk-tiled"
static bool hxk_tiled, hxk_requested_tiled;
/* Upscaler modes 4 (K) and 5 (Hybrid): a chain built for another image layout must be drained and rebuilt. */
static bool hxk_format_changed(int mode)
{
    return (mode == 4 && hxk_requested_rg16 != hxk_rg16) || (mode >= 4 && hxk_requested_tiled != hxk_tiled) ||
           (mode == 5 && hxk_requested_ls1 != hxk_ls1);
}
static unsigned hxk_present_mask = 0;

struct HxkBinding
{
    uint32_t binding;
    VkDescriptorType type;
    uint32_t count;
};

struct HxkStageMeta
{
    HxkBinding b[24];
    uint32_t nb;
    bool has_push; /* a function reads the push constants; a block that is only declared does not count */
};

static struct
{
    f4_stream file;
    bool file_open;
    bool wave32;
    hxk::Model model;
    HxkStageMeta meta[33];
    /* GPU resources strictly inside g_f4.pool */
    VkBuffer arena, sums, reduced, const_ubo;
    VmaAllocation arena_a, sums_a, reduced_a, const_ubo_a;
    VkImage images[7]; /* roles 80..86 */
    VmaAllocation img_a[7];
    VkImageView views[7];
    VkSampler point, linear;
    bool hybrid;
    bool tiled; /* images 82..86 as they were created */
    VkImage mid;
    VmaAllocation mid_a;
    VkImageView mid_view;
    VkDescriptorSet easu;
    /* HXK_FIN_LANCZOS2_AR - 1 .. : a pipeline that did not compile stays null, and EASU runs for it */
    int spatial_built;
    struct
    {
        VkDescriptorSetLayout dsl;
        VkPipelineLayout pl;
        VkPipeline pipe;
        VkDescriptorSet set;
    } spatial[HXK_SPATIAL];
    /* LS1 finish: 0 tone map to RGBA8, 1 the user's network, 2 residual composite. EASU is always built as well */
    bool ls1;
    int ls1_built;
    uint64_t ls1_charge;
    struct
    {
        VkDescriptorSetLayout dsl;
        VkPipelineLayout pl;
        VkPipeline pipe;
        VkDescriptorSet set;
    } ls1_pass[3];
    VkImage ls1_img[2]; /* RGBA8 2560x1440, R16F residual 5120x2880 */
    VmaAllocation ls1_img_a[2];
    VkImageView ls1_view[2];
    /* Descriptor sets (total = 82 at the most, fits well inside f4_dpool_make maxSets=256). Storage buffers at the most:
     * exposure 5, input 32, network 27 x 3 (bindings 12, 13, 14), output 4, parameter copy 16 */
    VkDescriptorSet set_expo[3];         /* stages 0, 1, 2 */
    VkDescriptorSet set_keep;            /* stage 4 */
    VkDescriptorSet set_input[F4_RING][4]; /* stage 3: [slot][(odd<<1)|reset] */
    VkDescriptorSet set_net[27];         /* stages 5..31 */
    VkDescriptorSet set_out[4];          /* stage 32: [(odd<<1)|reset] */
    VkDescriptorSet set_par[F4_RING];    /* stage 33 (hxk_par_copy): [slot] */
    uint64_t origin;
    uint64_t reset_seq;
    volatile uint32_t need_reset;
    uint32_t initial_retries;
    bool initial_logged;
    char last_err[128];
} hxk_live;

/* Back to EASU, before the chain's first block. False: LS1 was not on */
static bool hxk_ls1_drop(const char *why)
{
    if (!hxk_ls1_ready)
        return false;
    hxk_ls1_ready = hxk_live.ls1 = false;
    for (int i = 0; i < 2; ++i)
    {
        if (hxk_hybrid_bytes[i] >= HXK_LS1_BYTES)
            hxk_hybrid_bytes[i] -= HXK_LS1_BYTES;
        f4_var_tab[F4_NVAR - 2 + i].scratch = hxk_hybrid_bytes[i];
    }
    F4L("K Hybrid finish: LS1 not used (%s) - EASU\n", why);
    return true;
}

/* Pure zero-heap SPIR-V set-0 binding & push-constant reflection for Model K stages. */
static bool hxk_f4_reflect_spv(const uint32_t *w, size_t n, HxkStageMeta *out)
{
    if (!w || !out || n < 5 || w[0] != 0x07230203u)
        return false;
    memset(out, 0, sizeof(*out));
    struct Pair { uint32_t k, v; };
    struct Tri  { uint32_t a, b, c; };
    Pair binds[64]; uint32_t nbinds = 0;
    Pair imgs[64];  uint32_t nimgs = 0;
    uint32_t samps[32]; uint32_t nsamps = 0;
    Tri arrs[32];   uint32_t narrs = 0;
    Tri ptrs[64];   uint32_t nptrs = 0;
    Tri vars[64];   uint32_t nvars = 0;
    uint32_t push = 0;
    auto find_pair = [](const Pair *a, uint32_t cnt, uint32_t key, uint32_t *val) -> bool {
        for (uint32_t i = 0; i < cnt; i++)
            if (a[i].k == key) { *val = a[i].v; return true; }
        return false;
    };
    auto find_const = [&](uint32_t id, uint32_t *val) -> bool {
        for (size_t pos = 5; pos < n;)
        {
            const uint32_t op = w[pos] & 0xffffu;
            const uint32_t ln = w[pos] >> 16;
            if (!ln || ln > n - pos)
                return false;
            if (op == 43u && ln >= 4u && w[pos + 2] == id)
            {
                *val = w[pos + 3];
                return true;
            }
            pos += ln;
        }
        return false;
    };
    for (size_t pos = 5; pos < n;)
    {
        const uint32_t op = w[pos] & 0xffffu;
        const uint32_t ln = w[pos] >> 16;
        if (!ln || ln > n - pos)
            return false;
        const uint32_t *x = w + pos + 1;
        if (op == 71u && ln >= 4u && x[1] == 33u) /* OpDecorate Binding */
        {
            if (nbinds >= 64u) return false;
            binds[nbinds++] = {x[0], x[2]};
        }
        else if (op == 71u && ln >= 4u && x[1] == 34u && x[2] != 0u) /* DescriptorSet != 0 */
            return false;
        else if (op == 25u && ln >= 8u) /* OpTypeImage */
        {
            if (nimgs >= 64u) return false;
            imgs[nimgs++] = {x[0], x[6]};
        }
        else if (op == 26u && ln >= 2u) /* OpTypeSampler */
        {
            if (nsamps >= 32u) return false;
            samps[nsamps++] = x[0];
        }
        else if (op == 28u && ln >= 4u) /* OpTypeArray */
        {
            if (narrs >= 32u) return false;
            arrs[narrs++] = {x[0], x[1], x[2]};
        }
        else if (op == 32u && ln >= 4u && (x[1] == 0u || x[1] == 2u || x[1] == 12u)) /* Descriptor OpTypePointer */
        {
            if (nptrs >= 64u) return false;
            ptrs[nptrs++] = {x[0], x[1], x[2]};
        }
        else if (op == 59u && ln >= 4u) /* OpVariable */
        {
            if (x[2] == 9u)
                push = x[1];
            else if (x[2] == 0u || x[2] == 2u || x[2] == 12u)
            {
                if (nvars >= 64u) return false;
                vars[nvars++] = {x[0], x[1], x[2]};
            }
        }
        else if (push && ln >= 4u && (op == 61u || op == 65u || op == 66u || op == 83u)) /* OpLoad, Op(InBounds)AccessChain, OpCopyObject */
            out->has_push |= x[2] == push;
        else if (push && op == 57u) /* OpFunctionCall */
            for (uint32_t i = 3; i + 1u < ln; i++)
                out->has_push |= x[i] == push;
        pos += ln;
    }
    for (uint32_t i = 0; i < nvars; i++)
    {
        uint32_t bnum = 0;
        if (!find_pair(binds, nbinds, vars[i].b, &bnum))
            continue;
        if (out->nb >= 24u)
            return false;
        uint32_t t = 0;
        for (uint32_t p = 0; p < nptrs; p++)
            if (ptrs[p].a == vars[i].a) { t = ptrs[p].c; break; }
        VkDescriptorType dt = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uint32_t cnt = 1;
        if (vars[i].c == 2u) /* Uniform */
            dt = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (vars[i].c == 0u) /* UniformConstant */
        {
            for (uint32_t a = 0; a < narrs; a++)
                if (arrs[a].a == t)
                {
                    uint32_t cval = 1;
                    if (!find_const(arrs[a].c, &cval) || cval == 0u)
                        return false;
                    cnt = cval;
                    t = arrs[a].b;
                    break;
                }
            uint32_t sampled = 0;
            if (find_pair(imgs, nimgs, t, &sampled))
                dt = sampled == 2u ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            else
            {
                bool is_samp = false;
                for (uint32_t s = 0; s < nsamps; s++)
                    if (samps[s] == t) { is_samp = true; break; }
                if (!is_samp)
                    return false;
                dt = VK_DESCRIPTOR_TYPE_SAMPLER;
            }
        }
        out->b[out->nb++] = {bnum, dt, cnt};
    }
    /* With a push range in the pipeline layout, ps5vk writes the push block's descriptor over set 0 binding 32
     * (PSBC_GALLIUM_UBO_BINDING_BASE). Stages 0-4 declare a push block they never read and have their main input at 32:
     * with has_push from the declaration alone they read that block, so the exposure was wrong in every frame. */
    if (out->has_push)
        for (uint32_t i = 0; i < out->nb; i++)
            if (out->b[i].binding == 32u)
                return false;
    /* Sort bindings ascending so layout order matches PSBC compiler expectations. */
    for (uint32_t i = 1; i < out->nb; i++)
    {
        HxkBinding key = out->b[i];
        uint32_t j = i;
        while (j > 0 && out->b[j - 1].binding > key.binding)
        {
            out->b[j] = out->b[j - 1];
            j--;
        }
        out->b[j] = key;
    }
    return true;
}

static bool hxk_f4_bundle_path(char *out, size_t n, uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh, bool wave32)
{
    const int k = wave32 ? snprintf(out, n, "%s/model-k-w32-%ux%u-%ux%u.hxbin", HX_BYOF_DIR, lw, lh, ow, oh)
                         : snprintf(out, n, "%s/model-k-%ux%u-%ux%u.hxbin", HX_BYOF_DIR, lw, lh, ow, oh);
    return k > 0 && (size_t)k < n;
}

static void hxk_f4_probe(uint32_t max_extent_2d)
{
    hxk_hybrid_bytes[0] = hxk_hybrid_bytes[1] = 0;
    hxk_ls1_ready = false;
    unsigned mask = 0;
    for (int i = 0; i < HXK_BYOF_PAIRS; i++)
    {
        HxkByofPair &P = g_hxk_pairs[i];
        P.present = false;
        P.wave32 = false;
        P.vram_bytes = 0;
        if (P.oh == 2160 && !hxk_native_4k) continue;
        char path[192];
        int fd = -1;
        bool w32 = true;
        if (hxk_f4_bundle_path(path, sizeof(path), P.lw, P.lh, P.ow, P.oh, true))
            fd = open(path, O_RDONLY);
        if (fd < 0)
        {
            w32 = false;
            if (hxk_f4_bundle_path(path, sizeof(path), P.lw, P.lh, P.ow, P.oh, false))
                fd = open(path, O_RDONLY);
        }
        if (fd < 0)
            continue;
        struct stat st = {};
        HxkHeader hdr = {};
        const bool ok = fstat(fd, &st) == 0 && st.st_size >= (off_t)sizeof(hdr) &&
                        f4_read_exact(fd, &hdr, sizeof(hdr)) &&
                        hxk_header_ok(&hdr, (uint64_t)st.st_size) &&
                        hdr.lw == P.lw && hdr.lh == P.lh && hdr.ow == P.ow && hdr.oh == P.oh &&
                        (bool(hdr.flags & HXK_WAVE32) == w32);
        close(fd);
        if (!ok)
        {
            F4L("HelixSR K BYOF: skipped %s (invalid HXPS5K01 header or flags mismatch)\n", path);
            continue;
        }
        if (max_extent_2d < hdr.layout.w84)
        {
            F4L("HelixSR K BYOF: found %s but maxImageDimension2D=%u < %u (PS5VK_MAX_EXTENT_2D=8192 required)\n",
                path, max_extent_2d, hdr.layout.w84);
            continue;
        }
        const uint64_t min_vram = hxk::f4_bytes(hdr, hxk_rg16, hxk_tiled);
        if (i < 2)
            hxk_hybrid_bytes[i] = (uint32_t)hxk::f4_bytes(hdr, false, hxk_tiled) + HXK_MID_BYTES;
        P.present = true;
        P.wave32 = w32;
        P.vram_bytes = (uint32_t)min_vram;
        mask |= 1u << i;
        F4L("HelixSR K BYOF: found %s (%s%s%s, 33+1 pipelines, min %.2f MiB VRAM, maxImageDimension2D=%u, %.2f MiB file)\n",
            path, w32 ? "Wave32" : "base", (hdr.flags & HXK_NT) ? "+NT" : "",
            (hdr.flags & HXK_FLAG_RO_WEIGHTS) ? "+RO weights" : "",
            (double)min_vram / 1048576.0, max_extent_2d, (double)st.st_size / 1048576.0);
    }
    if (hxk_ls1 && (mask & 3u))
    {
        ls1::Pack pack;
        const char *const why = pack.verify(HXK_LS1_PACK);
        hxk_ls1_ready = !why;
        if (why)
            F4L("K Hybrid finish: LS1 asked, " HXK_LS1_PACK ": %s - EASU\n", why);
        else
        {
            for (auto &bytes : hxk_hybrid_bytes)
                if (bytes) bytes += HXK_LS1_BYTES;
            F4L("K Hybrid finish: LS1 Performance, sharpness %d, +%.1f MiB VRAM\n", hxk_ls1 - 1,
                (double)HXK_LS1_BYTES / 1048576.0);
        }
    }
    else if ((mask & 3u) && sw_on(HXK_LS1_FLAG))
        F4L("K Hybrid finish: LS1 picked, no " HXK_LS1_PACK " - EASU\n");
    __atomic_store_n(&hxk_present_mask, mask, __ATOMIC_RELEASE);
    if (!mask)
        F4L("HelixSR K BYOF: no model-k-*.hxbin ready in %s (maxImageDimension2D=%u)\n", HX_BYOF_DIR, max_extent_2d);
}

static unsigned hxk_input_mask(void)
{
    return __atomic_load_n(&hxk_present_mask, __ATOMIC_ACQUIRE) & 3u;
}

static bool hxk_f4_any_present(void)
{
    return __atomic_load_n(&hxk_present_mask, __ATOMIC_ACQUIRE) != 0;
}

static const char *hxk_f4_pairs_help(unsigned out_h)
{
    const unsigned mask = __atomic_load_n(&hxk_present_mask, __ATOMIC_ACQUIRE);
    static const char *const inputs[] = {
        "No K pack for this output. Check /data/helixsr/ and VRAM.",
        "HELIXSR K input: 720p.", "HELIXSR K input: 1080p.", "HELIXSR K inputs: 720/1080p.",
        "HELIXSR K input: 1440p.", "HELIXSR K inputs: 720/1440p.",
        "HELIXSR K inputs: 1080/1440p.", "HELIXSR K inputs: 720/1080/1440p."
    };
    return inputs[(mask >> (out_h == 2160u ? 3u : 0u)) & 7u];
}

static void hxk_f4_free_file(void)
{
    if (hxk_live.file_open)
    {
        f4_stream_close(&hxk_live.file);
        hxk_live.file_open = false;
    }
}

static void hxk_ls1_free_resources(void)
{
    for (int i = 0; i < 2; i++)
    {
        if (hxk_live.ls1_view[i]) vkDestroyImageView(g_f4.dev, hxk_live.ls1_view[i], nullptr);
        if (hxk_live.ls1_img[i]) vmaDestroyImage(g_f4.va, hxk_live.ls1_img[i], hxk_live.ls1_img_a[i]);
        hxk_live.ls1_view[i] = VK_NULL_HANDLE;
        hxk_live.ls1_img[i] = VK_NULL_HANDLE;
        hxk_live.ls1_img_a[i] = VK_NULL_HANDLE;
    }
    for (auto &p : hxk_live.ls1_pass)
    {
        if (p.pipe) vkDestroyPipeline(g_f4.dev, p.pipe, nullptr);
        if (p.pl) vkDestroyPipelineLayout(g_f4.dev, p.pl, nullptr);
        if (p.dsl) vkDestroyDescriptorSetLayout(g_f4.dev, p.dsl, nullptr);
        p = {}; // sets belong to the variant pool
    }
    hxk_live.ls1_built = 0;
    g_f4.bytes -= hxk_live.ls1_charge;
    hxk_live.ls1_charge = 0;
}

static void hxk_f4_release(void)
{
    hxk_f4_free_file();
    hxk_ls1_free_resources();
    const auto free_pass = [](const auto &p) {
        if (p.pipe) vkDestroyPipeline(g_f4.dev, p.pipe, nullptr);
        if (p.pl) vkDestroyPipelineLayout(g_f4.dev, p.pl, nullptr);
        if (p.dsl) vkDestroyDescriptorSetLayout(g_f4.dev, p.dsl, nullptr);
    };
    for (const auto &p : hxk_live.spatial) free_pass(p);
    if (hxk_live.mid_view) vkDestroyImageView(g_f4.dev, hxk_live.mid_view, nullptr);
    if (hxk_live.mid) vmaDestroyImage(g_f4.va, hxk_live.mid, hxk_live.mid_a);
    for (unsigned i = 0; i < 7; i++)
    {
        if (hxk_live.views[i])
            vkDestroyImageView(g_f4.dev, hxk_live.views[i], nullptr);
        if (hxk_live.images[i])
            vmaDestroyImage(g_f4.va, hxk_live.images[i], hxk_live.img_a[i]);
    }
    if (hxk_live.arena)
        vmaDestroyBuffer(g_f4.va, hxk_live.arena, hxk_live.arena_a);
    if (hxk_live.sums)
        vmaDestroyBuffer(g_f4.va, hxk_live.sums, hxk_live.sums_a);
    if (hxk_live.reduced)
        vmaDestroyBuffer(g_f4.va, hxk_live.reduced, hxk_live.reduced_a);
    if (hxk_live.const_ubo)
        vmaDestroyBuffer(g_f4.va, hxk_live.const_ubo, hxk_live.const_ubo_a);
    if (hxk_live.point)
        vkDestroySampler(g_f4.dev, hxk_live.point, nullptr);
    if (hxk_live.linear)
        vkDestroySampler(g_f4.dev, hxk_live.linear, nullptr);
    memset(&hxk_live, 0, sizeof(hxk_live));
}

/* Step 0: verify HXPS5K01 header, full-file FNV-1a stream checkpoints, and part 0 (constants + 28x8 spans).
 * Part 1 (3.45 MiB arena weights) is NOT read until step 34, keeping host heap <= 149 KiB during all 33 compiles. */
static bool hxk_f4_load_header(int pair_idx, bool hybrid)
{
    hxk_live.hybrid = hybrid;
    hxk_live.ls1 = hybrid && hxk_ls1_ready;
    hxk_live.ls1_built = hxk_live.spatial_built = 0;
    hxk_f4_free_file();
    hxk_live.model.ready = false;
    hxk_live.last_err[0] = 0;
    if (pair_idx < 0 || pair_idx >= HXK_BYOF_PAIRS || !g_hxk_pairs[pair_idx].present)
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "Model K pack unavailable");
        F4L("HelixSR K BYOF: row %d: %s\n", pair_idx, hxk_live.last_err);
        return false;
    }
    const HxkByofPair &P = g_hxk_pairs[pair_idx];
    const f4_variant &active = f4_var_tab[g_f4.var];
    if ((hybrid && pair_idx >= 2) || active.lw != P.lw || active.lh != P.lh ||
        active.ow != (hybrid ? 3840u : P.ow) || active.oh != (hybrid ? 2160u : P.oh))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "pack/variant dimensions differ");
        F4L("HelixSR K BYOF: row %d variant %d: %s\n", pair_idx, g_f4.var, hxk_live.last_err);
        return false;
    }
    char path[192];
    if (!hxk_f4_bundle_path(path, sizeof(path), P.lw, P.lh, P.ow, P.oh, P.wave32))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "invalid bundle path");
        return false;
    }
    const auto refuse = [&](const char *why) {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "%s", why);
        F4L("HelixSR K BYOF: %s: %s\n", path, why);
        hxk_f4_free_file();
        return false;
    };
    if (g_f4.max_extent_2d < 2u * P.ow)
        return refuse("insufficient maxImageDimension2D");
    if (!f4_stream_open(&hxk_live.file, path))
        return refuse("model file missing");
    hxk_live.file_open = true;
    HxkHeader &h = hxk_live.model.h;
    if (!f4_stream_read(&hxk_live.file, 0, &h, sizeof(h)) || !hxk_header_ok(&h, hxk_live.file.size))
        return refuse("invalid HXPS5K01 header");
    if (h.lw != P.lw || h.lh != P.lh || h.ow != P.ow || h.oh != P.oh)
        return refuse("unexpected Model K dimensions");
    if (bool(h.flags & HXK_WAVE32) != P.wave32)
        return refuse("wave profile changed");
    const uint64_t min_vram = hxk::f4_bytes(h, !hybrid && hxk_rg16, hxk_tiled) + (hybrid ? HXK_MID_BYTES : 0u) +
                              (hxk_live.ls1 ? HXK_LS1_BYTES : 0u);
    if (!g_f4.pool || g_f4.pool_bytes < min_vram)
    {
        F4L("HelixSR K BYOF: VRAM reservation too small (need >= %.2f MiB, pool %.1f MiB)\n",
            (double)min_vram / 1048576.0, (double)g_f4.pool_bytes / 1048576.0);
        return refuse("not enough VRAM reservation");
    }
    uint64_t checksum = 14695981039346656037ull;
    if (!f4_stream_read(&hxk_live.file, 0, nullptr, hxk_live.file.size, &checksum))
        return refuse("model file read error");
    const HxkPart &p0 = h.part[0];
    const uint8_t *d0 = f4_stream_part(&hxk_live.file, p0.offset, p0.size);
    if (!d0 || p0.size != 7456u || !hxk_part_ok(&h, 0, d0, p0.size))
        return refuse("constants part damaged");
    if (!hxk::spans(hxk_live.model, d0 + 4768))
        return refuse("invalid arena spans");
    memcpy(hxk_live.model.constants, d0, sizeof(hxk_live.model.constants));
    hxk_live.wave32 = P.wave32;
    F4L("HelixSR K BYOF: verified header & spans %s (%s%s%s, arena %.2f MiB, min VRAM %.2f MiB / %.1f MiB pool)\n",
        path, P.wave32 ? "Wave32" : "base", (h.flags & HXK_NT) ? "+NT" : "",
        (h.flags & HXK_FLAG_RO_WEIGHTS) ? "+RO weights" : "",
        (double)h.layout.win[3] / 1048576.0, (double)min_vram / 1048576.0, (double)g_f4.pool_bytes / 1048576.0);
    return true;
}

static bool hxk_f4_compile_to(VkDescriptorSetLayout *dsl, VkPipelineLayout *pl, VkPipeline *pipe, const char *name,
                              const uint32_t *spv, uint32_t words, const HxkStageMeta &meta, uint32_t push_bytes)
{
    VkDescriptorSetLayoutBinding lb[24] = {};
    for (uint32_t i = 0; i < meta.nb; i++)
    {
        lb[i].binding = meta.b[i].binding;
        lb[i].descriptorType = meta.b[i].type;
        lb[i].descriptorCount = meta.b[i].count;
        lb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = meta.nb;
    lci.pBindings = lb;
    VkResult r = vkCreateDescriptorSetLayout(g_f4.dev, &lci, nullptr, dsl);
    if (r != VK_SUCCESS) *dsl = VK_NULL_HANDLE;
    if (r == VK_SUCCESS)
    {
        VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, push_bytes};
        VkPipelineLayoutCreateInfo pci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pci.setLayoutCount = 1;
        pci.pSetLayouts = dsl;
        pci.pushConstantRangeCount = meta.has_push ? 1u : 0u;
        pci.pPushConstantRanges = meta.has_push ? &pr : nullptr;
        r = vkCreatePipelineLayout(g_f4.dev, &pci, nullptr, pl);
        if (r != VK_SUCCESS) *pl = VK_NULL_HANDLE;
    }
    VkShaderModule sm = VK_NULL_HANDLE;
    if (r == VK_SUCCESS)
    {
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        smi.codeSize = (size_t)words * 4u;
        smi.pCode = spv;
        r = vkCreateShaderModule(g_f4.dev, &smi, nullptr, &sm);
    }
    if (r != VK_SUCCESS)
    {
        F4L("  %s: layout/module FAILED %d\n", name, (int)r);
        return false;
    }
    F4L("  compile %-10s (%6u bytes SPIR-V) ...\n", name, words * 4u);
    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = sm;
    ci.stage.pName = "main";
    ci.layout = *pl;
    const uint64_t t0 = tsc();
    const f4sc_counts c0 = f4sc_n;
    lsfg_heap_scope(1);
    __atomic_store_n(&f4sc_scope, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_drv_quiet, g_f4_drv_dbg || !f4sc_dir[0] ? 0 : 1, __ATOMIC_RELEASE);
    r = vkCreateComputePipelines(g_f4.dev, VK_NULL_HANDLE, 1, &ci, nullptr, pipe);
    __atomic_store_n(&g_drv_quiet, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&f4sc_scope, 0, __ATOMIC_RELEASE);
    lsfg_heap_scope(-1);
    const uint64_t t1 = tsc();
    g_f4_load.compile_ns += TSC_NS(t0, t1);
    g_f4_load.kernels++;
    const char *const how = f4sc_n.hits != c0.hits                   ? "from the cache"
                            : f4sc_n.bad != c0.bad                   ? "compiled, the cached one was bad"
                            : f4sc_n.store_failed != c0.store_failed ? "compiled, NOT cached"
                            : f4sc_n.stored != c0.stored             ? "compiled, cached"
                                                                     : "compiled";
    size_t a_size = 0, a_used = 0, a_live = 0, a_peak = 0, a_miss_max = 0;
    unsigned long long a_allocs = 0, a_full = 0, a_miss_bytes = 0;
    lsfg_heap_arena_stats(&a_size, &a_used, &a_live, &a_peak, &a_allocs, &a_full);
    lsfg_heap_arena_misses(&a_miss_bytes, &a_miss_max);
    F4L("  compile %-10s -> %d in %llu ms | arena cut %zu/%zu KiB, held %zu KiB, %llu misses | %s\n",
        name, (int)r, (unsigned long long)(TSC_NS(t0, t1) / 1000000ull), a_used >> 10, a_size >> 10, a_live >> 10,
        a_full, how);
    vkDestroyShaderModule(g_f4.dev, sm, nullptr);
    if (r != VK_SUCCESS)
        *pipe = VK_NULL_HANDLE;
    return r == VK_SUCCESS;
}

static bool hxk_f4_compile_one(int k, const char *name, const uint32_t *spv, uint32_t words, const HxkStageMeta &meta)
{
    return hxk_f4_compile_to(&g_f4.dsl[k], &g_f4.pl[k], &g_f4.pipe[k], name, spv, words, meta,
                             k == HXK_PIPE_EASU ? 24u : 96u);
}

/* The network comes from the user's pack, checked again here, the two wrappers from hxk_ls1_spv.h. */
static bool hxk_ls1_compile(int pass)
{
    static const char *const names[3] = {"ls1_pre", "ls1_net", "ls1_post"};
    HxkStageMeta meta = {};
    meta.b[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    meta.b[1] = {1, pass ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1};
    meta.b[2] = {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1};
    meta.nb = pass ? 3 : 2;
    uint32_t words = 0;
    uint32_t *code = nullptr;
    if (pass == 1)
    {
        meta.b[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        ls1::Pack pack;
        if (!pack.verify(HXK_LS1_PACK))
            code = pack.load((uint32_t)(hxk_ls1 - 1), &words);
    }
    else
    {
        const int i = pass / 2;
        words = g_hxk_ls1_spv_words[i];
        code = (uint32_t *)malloc(words * 4u);
        if (code && !spv_inflate::unpack(g_hxk_ls1_spv_packed[i], (uint8_t *)code, words * 4u))
        {
            free(code);
            code = nullptr;
        }
    }
    if (!code)
        return false;
    if (hxk_live.wave32)
        code[2] = 0x4832u;
    auto &p = hxk_live.ls1_pass[pass];
    const bool ok = hxk_f4_compile_to(&p.dsl, &p.pl, &p.pipe, names[pass], code, words, meta, 0u);
    free(code);
    return ok;
}

/* EASU's bindings and push constants */
static bool hxk_spatial_compile(int i)
{
    static const char *const names[HXK_SPATIAL] = {"lanczos2ar", "catmullrom", "jinc2ar"};
    HxkStageMeta meta = {};
    meta.nb = 2;
    meta.b[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    meta.b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1};
    meta.has_push = true;
    const uint32_t words = g_hxk_spatial_spv_words[i];
    uint32_t *code = (uint32_t *)malloc(words * 4u);
    if (!code) return false;
    bool ok = spv_inflate::unpack(g_hxk_spatial_spv_packed[i], (uint8_t *)code, words * 4u);
    if (ok)
    {
        if (hxk_live.wave32) code[2] = 0x4832u;
        auto &p = hxk_live.spatial[i];
        ok = hxk_f4_compile_to(&p.dsl, &p.pl, &p.pipe, names[i], code, words, meta, 24u);
    }
    free(code);
    return ok;
}

static bool hxk_f4_compile_stage(int k)
{
    char label[24];
    if (k == HXK_PIPE_EASU && hxk_live.hybrid)
    {
        if (g_f4.pipe[k] && hxk_live.spatial_built < HXK_SPATIAL) /* EASU is there: the other finishes, one a step */
        {
            const int i = hxk_live.spatial_built++;
            if (!hxk_spatial_compile(i))
                F4L("K Hybrid finish: %s did not compile - EASU in its place\n", HXK_FIN_NAMES[i + 1]);
            if (hxk_live.spatial_built < HXK_SPATIAL || hxk_live.ls1)
                --g_f4.step;
            return true;
        }
        if (hxk_live.ls1 && g_f4.pipe[k]) /* then one LS1 pipeline a step */
        {
            if (!hxk_ls1_compile(hxk_live.ls1_built))
            {
                hxk_ls1_free_resources();
                hxk_ls1_drop("its pack or a pipeline failed");
            }
            else if (++hxk_live.ls1_built < 3)
                --g_f4.step;
            return true;
        }
        HxkStageMeta meta = {};
        meta.nb = 2;
        meta.b[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
        meta.b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1};
        meta.has_push = true;
        const uint32_t words = g_hxk_easu_spv_words[0];
        uint32_t *code = (uint32_t *)malloc(words * 4u);
        if (!code) return false;
        bool ok = spv_inflate::unpack(g_hxk_easu_spv_packed[0], (uint8_t *)code, words * 4u);
        if (ok)
        {
            if (hxk_live.wave32) code[2] = 0x4832u;
            ok = hxk_f4_compile_one(k, "easu_4k_fp32", code, words, meta);
        }
        free(code);
        if (ok)
            --g_f4.step; /* the same step again, for the other finishes */
        return ok;
    }
    if (k == HXK_PIPE_PAR)
    {
        HxkStageMeta pm = {};
        pm.nb = 2;
        pm.b[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
        pm.b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1};
        pm.has_push = false;
        uint32_t words = (uint32_t)(sizeof(hxk_par_copy_spv) / sizeof(hxk_par_copy_spv[0]));
        /* Match Wave32 generator marker so all dispatches in a Wave32 K block pass hx_w32_guard. */
        uint32_t local_spv[1024];
        static_assert(sizeof(hxk_par_copy_spv) <= sizeof(local_spv), "hxk_par_copy_spv exceeds local_spv");
        if (words > 1024u)
        {
            snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "HXK_par SPIR-V too large (%u words)", words);
            return false;
        }
        memcpy(local_spv, hxk_par_copy_spv, words * 4u);
        if (hxk_live.wave32 && words >= 5u)
            local_spv[2] = 0x4832u;
        return hxk_f4_compile_one(HXK_PIPE_PAR, "HXK_par", local_spv, words, pm);
    }
    if (!hxk_live.file_open || k < 0 || k >= 33)
        return false;
    const HxkHeader &h = hxk_live.model.h;
    const HxkPart &sp = h.part[k + 2];
    const uint64_t r0 = f4_ns();
    const uint8_t *raw = f4_stream_part(&hxk_live.file, sp.offset, sp.size);
    g_f4_load.read_ns += f4_ns() - r0;
    if (!raw || !hxk_part_ok(&h, (unsigned)(k + 2), raw, sp.size))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "shader part %d damaged", k);
        return false;
    }
    const uint32_t *w = reinterpret_cast<const uint32_t *>(raw);
    const uint32_t words = sp.size / 4u;
    if (!hxk_f4_reflect_spv(w, words, &hxk_live.meta[k]))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "shader %d reflect failed", k);
        return false;
    }
    snprintf(label, sizeof(label), "HXK_s%02d", k);
    return hxk_f4_compile_one(k, label, w, words, hxk_live.meta[k]);
}

static bool hxk_f4_resources(void)
{
    hxk_live.last_err[0] = 0;
    if (!hxk_live.file_open)
        return false;
    const HxkHeader &h = hxk_live.model.h;
    const HxkLayout &l = h.layout;
    const uint64_t min_need = hxk::f4_bytes(h, !hxk_live.hybrid && hxk_rg16, hxk_tiled) + (hxk_live.hybrid ? HXK_MID_BYTES : 0u) +
                              (hxk_live.ls1 ? HXK_LS1_BYTES : 0u);
    if (!g_f4.pool || g_f4.pool_bytes < min_need)
    {
        F4L("HelixSR K BYOF OOM guard: need >= %.2f MiB, pool %.1f MiB\n",
            (double)min_need / 1048576.0, (double)g_f4.pool_bytes / 1048576.0);
        return false;
    }
    const uint64_t bytes_before = g_f4.bytes;
    const uint32_t expo_bytes = hxk_expo_bytes(&h);
    const uint32_t cubo_bytes = hxk_live.ls1 ? 2304u : 2048u; /* + LS1's constants */

    /* Samplers: point (nearest) and linear, clamp-to-edge. */
    VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.magFilter = sc.minFilter = VK_FILTER_NEAREST;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sc.maxLod = VK_LOD_CLAMP_NONE;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &hxk_live.point) != VK_SUCCESS)
        return false;
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &hxk_live.linear) != VK_SUCCESS)
        return false;

    /* Buffers strictly inside the session reservation (inside_only = true). */
    void *arena_ptr = nullptr, *sums_ptr = nullptr, *red_ptr = nullptr, *cubo_ptr = nullptr;
    if (!f4_buffer((uint32_t)l.win[3], VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &hxk_live.arena, &hxk_live.arena_a,
                   &arena_ptr, "HXK arena", true) ||
        !f4_buffer(expo_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &hxk_live.sums, &hxk_live.sums_a,
                   &sums_ptr, "HXK expo sums", true) ||
        !f4_buffer(expo_bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &hxk_live.reduced, &hxk_live.reduced_a,
                   &red_ptr, "HXK expo reduced", true) ||
        !f4_buffer(cubo_bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &hxk_live.const_ubo, &hxk_live.const_ubo_a,
                   &cubo_ptr, "HXK const UBO", true))
        return false;

    memset(arena_ptr, 0, (size_t)l.win[3]);
    memset(sums_ptr, 0, expo_bytes);
    memset(red_ptr, 0, expo_bytes);
    memset(cubo_ptr, 0, cubo_bytes);
    /* Constant auxiliary UBOs 0, 1, 2, 4 (288 B each, aligned to 512 B). */
    memcpy((uint8_t *)cubo_ptr + 0,    hxk_live.model.constants + 0 * 288, 288);
    memcpy((uint8_t *)cubo_ptr + 512,  hxk_live.model.constants + 1 * 288, 288);
    memcpy((uint8_t *)cubo_ptr + 1024, hxk_live.model.constants + 2 * 288, 288);
    memcpy((uint8_t *)cubo_ptr + 1536, hxk_live.model.constants + 4 * 288, 288);
    if (hxk_live.ls1)
    {
        /* sizes in and render, {unused x2, HDR input off, unused}, output size */
        static const uint32_t cb[12] = {2560, 1440, 2560, 1440, 0, 0, 0, 0, 3840, 2160, 0, 0};
        memcpy((uint8_t *)cubo_ptr + 2048, cb, sizeof(cb));
    }
    ps5vk_flush_cpu_cache(cubo_ptr, cubo_bytes);

    /* Stream part 1 (3.45 MiB packed tables + LUT) straight into CPU-mapped arena, then close stream immediately. */
    const HxkPart &p1 = h.part[1];
    const uint64_t r0 = f4_ns();
    const uint8_t *d1 = f4_stream_part(&hxk_live.file, p1.offset, p1.size);
    g_f4_load.read_ns += f4_ns() - r0;
    if (!d1 || p1.size < 4u || !hxk_part_ok(&h, 1, d1, p1.size))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "arena tables damaged");
        return false;
    }
    uint32_t items = 0;
    memcpy(&items, d1, 4);
    const uint8_t *cur = d1 + 4;
    const uint8_t *const end = d1 + p1.size;
    if (!items)
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "empty arena table");
        return false;
    }
    while (items--)
    {
        if (end - cur < 12)
        {
            snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "truncated arena span");
            return false;
        }
        uint64_t off = 0;
        uint32_t n = 0;
        memcpy(&off, cur, 8);
        memcpy(&n, cur + 8, 4);
        cur += 12;
        if (!n || (off | n) % 4u || n > (size_t)(end - cur) || off >= l.win[3] || n > l.win[3] - off)
        {
            snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "invalid arena span bounds");
            return false;
        }
        memcpy((uint8_t *)arena_ptr + off, cur, n);
        cur += n;
    }
    if (cur != end || !f4_stream_same(&hxk_live.file))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "model replaced while loading");
        return false;
    }
    ps5vk_flush_cpu_cache(arena_ptr, (size_t)l.win[3]);
    ps5vk_flush_cpu_cache(sums_ptr, expo_bytes);
    ps5vk_flush_cpu_cache(red_ptr, expo_bytes);
    hxk_f4_free_file(); /* release the 3.45 MiB stream buffer right away */

    /* 7 internal images (roles 80..86), strictly inside the session reservation. */
    static const char *const img_names[7] = {
        "HXK expo curr", "HXK expo prev", "HXK hist A", "HXK hist B",
        "HXK dbl A",     "HXK dbl B",     "HXK feat"
    };
    unsigned tiles = 0;
    for (unsigned i = 0; i < 7; i++)
    {
        const uint32_t w = i < 2 ? 1u : i < 4 ? l.ow : i < 6 ? l.w84 : l.w86;
        const uint32_t hh = i < 2 ? 1u : i < 4 ? l.oh : i < 6 ? l.h84 : l.h86;
        const VkFormat fmt = i < 2 ? VK_FORMAT_R16G16_SFLOAT :
            i == 4 || i == 5 ? (!hxk_live.hybrid && hxk_rg16 ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16_SFLOAT) :
            VK_FORMAT_R16G16B16A16_SFLOAT;
        if (!f4_image(w, hh, fmt, true, true, &hxk_live.images[i], &hxk_live.img_a[i], &hxk_live.views[i],
                      img_names[i], VK_NULL_HANDLE, true, true,
                      hxk_tiled && i >= 2 ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0))
            return false;
        void *ptr = nullptr;
        if (vmaMapMemory(g_f4.va, hxk_live.img_a[i], &ptr) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req = {};
        vkGetImageMemoryRequirements(g_f4.dev, hxk_live.images[i], &req);
        tiles += req.alignment >= (2u << 20); /* ps5vk: 2 MiB for tiles, 256 bytes for rows */
        memset(ptr, 0, (size_t)req.size); /* zero is zero in either layout */
        ps5vk_flush_cpu_cache(ptr, (size_t)req.size);
        vmaUnmapMemory(g_f4.va, hxk_live.img_a[i]);
    }

    hxk_live.tiled = tiles == 5;
    F4L("K images 82-86: %s (%u of 5 tiled, " HXK_TILED_FLAG " %s)\n",
        tiles == 0 ? "linear" : tiles == 5 ? "tiled 64KB_R_X" : "MIXED", tiles, hxk_tiled ? "on" : "off");
    if (tiles != (hxk_tiled ? 5u : 0u))
    {
        snprintf(hxk_live.last_err, sizeof(hxk_live.last_err), "unexpected K image layout");
        return false;
    }

    if (hxk_live.hybrid && !f4_image(2560, 1440, VK_FORMAT_R16G16B16A16_SFLOAT, true, true,
            &hxk_live.mid, &hxk_live.mid_a, &hxk_live.mid_view, "HXK 1440p", VK_NULL_HANDLE, true))
        return false;
    if (hxk_live.ls1)
    {
        const uint64_t before = g_f4.bytes;
        const bool allocated =
            f4_image(2560, 1440, VK_FORMAT_R8G8B8A8_UNORM, true, true, &hxk_live.ls1_img[0], &hxk_live.ls1_img_a[0],
                     &hxk_live.ls1_view[0], "LS1 input", VK_NULL_HANDLE, true) &&
            f4_image(5120, 2880, VK_FORMAT_R16_SFLOAT, true, true, &hxk_live.ls1_img[1], &hxk_live.ls1_img_a[1],
                      &hxk_live.ls1_view[1], "LS1 residual", VK_NULL_HANDLE, true);
        hxk_live.ls1_charge = g_f4.bytes - before;
        if (!allocated)
        {
            hxk_ls1_free_resources();
            hxk_ls1_drop("no memory for its images");
        }
    }

    /* Per-ring-slot UBO + parameter buffer (4096 B: [0..287] ubo[3], [512..3839] par 3328 B). */
    for (uint32_t i = 0; i < F4_RING; i++)
    {
        if (!f4_buffer(4096u, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                       &g_f4.ubo[i], &g_f4.ubo_a[i], &g_f4.ubo_map[i], "HXK slot UBO+par", true))
            return false;
        uint8_t *u = (uint8_t *)g_f4.ubo_map[i];
        memset(u, 0, 4096u);
        memcpy(u, hxk_live.model.constants + 3 * 288, 288);
        memcpy(u + 512, hxk_live.model.constants + 5 * 288, 3328);
        ps5vk_flush_cpu_cache(u, 4096u);
    }

    const uint64_t used = g_f4.bytes - bytes_before;
    const double free_mib = g_f4.pool_bytes > g_f4.bytes ? (double)(g_f4.pool_bytes - g_f4.bytes) / 1048576.0 : 0.0;
    F4L("HelixSR K BYOF VRAM: %.2f MiB allocated inside %.1f MiB reservation (%.2f MiB free)\n",
        (double)used / 1048576.0, (double)g_f4.pool_bytes / 1048576.0, free_mib);

    hxk_live.model.ready = true;
    hxk_live.origin = hxk_live.reset_seq = __atomic_load_n(&g_f4_use, __ATOMIC_ACQUIRE);
    __atomic_store_n(&hxk_live.need_reset, 0u, __ATOMIC_RELEASE);
    return true;
}

static VkImageView hxk_f4_view(unsigned id)
{
    if (id == 1u) return g_f4.dview[2];  /* game colour */
    if (id == 73u) return g_f4.dview[1]; /* game depth */
    if (id == 74u) return g_f4.dview[0]; /* game motion */
    if (id == 75u) return g_f4.dview[3]; /* game TAA output */
    if (id >= 80u && id <= 86u) return hxk_live.views[id - 80u];
    return VK_NULL_HANDLE;
}

static bool hxk_f4_alloc_set(const VkDescriptorSetLayout *dsl, VkDescriptorSet *out)
{
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = g_f4.dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = dsl;
    return vkAllocateDescriptorSets(g_f4.dev, &ai, out) == VK_SUCCESS;
}
static bool hxk_f4_alloc_set(int pipe_idx, VkDescriptorSet *out) { return hxk_f4_alloc_set(&g_f4.dsl[pipe_idx], out); }

static void hxk_f4_wbuf(VkDescriptorSet set, uint32_t binding, VkDescriptorType type,
                        VkBuffer buf, VkDeviceSize off, VkDeviceSize range)
{
    VkDescriptorBufferInfo bi = {buf, off, range};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set;
    w.dstBinding = binding;
    w.descriptorCount = 1;
    w.descriptorType = type;
    w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(g_f4.dev, 1, &w, 0, nullptr);
}

static void hxk_f4_wimg(VkDescriptorSet set, uint32_t binding, VkDescriptorType type, VkImageView view,
                        VkSampler sampler = VK_NULL_HANDLE)
{
    VkDescriptorImageInfo ii = {sampler, view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set;
    w.dstBinding = binding;
    w.descriptorCount = 1;
    w.descriptorType = type;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(g_f4.dev, 1, &w, 0, nullptr);
}

static void hxk_f4_wsamp(VkDescriptorSet set, uint32_t binding, uint32_t elem, VkSampler samp)
{
    VkDescriptorImageInfo ii = {samp, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set;
    w.dstBinding = binding;
    w.dstArrayElement = elem;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    w.pImageInfo = &ii;
    vkUpdateDescriptorSets(g_f4.dev, 1, &w, 0, nullptr);
}

static bool hxk_f4_descriptors(void)
{
    const HxkLayout &l = hxk_live.model.h.layout;
    const uint32_t expo_bytes = hxk_expo_bytes(&hxk_live.model.h);
    auto bind_dummy_122 = [](int st, VkDescriptorSet set) {
        for (uint32_t i = 0; i < hxk_live.meta[st].nb; i++)
            if (hxk_live.meta[st].b[i].binding == 122u)
                hxk_f4_wbuf(set, 122u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 0, 288);
    };

    /* Stage 0 (expo_sum), Stage 1 (dump_reduce), Stage 2 (dump_expo) */
    for (int st = 0; st < 3; st++)
        if (!hxk_f4_alloc_set(st, &hxk_live.set_expo[st]))
            return false;
    hxk_f4_wbuf(hxk_live.set_expo[0], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 0, 288);
    hxk_f4_wimg(hxk_live.set_expo[0], 32, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, hxk_f4_view(1));
    hxk_f4_wbuf(hxk_live.set_expo[0], 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.sums, 0, expo_bytes);
    bind_dummy_122(0, hxk_live.set_expo[0]);

    hxk_f4_wbuf(hxk_live.set_expo[1], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 512, 288);
    hxk_f4_wbuf(hxk_live.set_expo[1], 32, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.sums, 0, expo_bytes);
    hxk_f4_wbuf(hxk_live.set_expo[1], 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.reduced, 0, expo_bytes);
    bind_dummy_122(1, hxk_live.set_expo[1]);

    hxk_f4_wbuf(hxk_live.set_expo[2], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 1024, 288);
    hxk_f4_wbuf(hxk_live.set_expo[2], 32, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.reduced, 0, expo_bytes);
    hxk_f4_wimg(hxk_live.set_expo[2], 64, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, hxk_f4_view(80));
    bind_dummy_122(2, hxk_live.set_expo[2]);

    /* Stage 4 (dump_keep): copy current exposure 80 -> previous exposure 81 */
    if (!hxk_f4_alloc_set(4, &hxk_live.set_keep))
        return false;
    for (uint32_t i = 0; i < hxk_live.meta[4].nb; i++)
    {
        const uint32_t b = hxk_live.meta[4].b[i].binding;
        if (b == 0u) hxk_f4_wbuf(hxk_live.set_keep, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 1536, 288);
        else if (b == 32u) hxk_f4_wimg(hxk_live.set_keep, 32, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, hxk_f4_view(80));
        else if (b == 64u) hxk_f4_wimg(hxk_live.set_keep, 64, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, hxk_f4_view(81));
        else if (b == 96u) hxk_f4_wsamp(hxk_live.set_keep, 96, 0, hxk_live.point);
        else if (b == 122u) hxk_f4_wbuf(hxk_live.set_keep, 122, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 0, 288);
    }

    /* Stage 3 (dump_input): [slot][(odd<<1)|reset] */
    for (uint32_t slot = 0; slot < F4_RING; slot++)
    {
        for (uint32_t combo = 0; combo < 4; combo++)
        {
            const unsigned odd = (combo >> 1) & 1u;
            const unsigned rst = combo & 1u;
            const unsigned e = rst ? 80u : 81u;
            const unsigned in_ids[8] = {e, 80, 80, 73, 74, 82 + odd, 1, 86};
            VkDescriptorSet &set = hxk_live.set_input[slot][combo];
            if (!hxk_f4_alloc_set(3, &set))
                return false;
            hxk_f4_wbuf(set, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, g_f4.ubo[slot], 0, 288);
            for (unsigned i = 0; i < 8; i++)
                hxk_f4_wimg(set, 32u + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, hxk_f4_view(in_ids[i]));
            hxk_f4_wbuf(set, 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.arena, l.role[5].offset, l.role[5].size);
            hxk_f4_wsamp(set, 96, 0, hxk_live.point);
            hxk_f4_wsamp(set, 97, 0, hxk_live.point);
            hxk_f4_wsamp(set, 98, 0, hxk_live.point);
            hxk_f4_wsamp(set, 101, 0, hxk_live.linear);
            hxk_f4_wsamp(set, 103, 0, hxk_live.linear);
            bind_dummy_122(3, set);
        }
    }

    /* Stages 5..31 (network 0..26): window 0 or window 1 at binding 12 (and 13 if declared).
     * Binding 14, in the eight stages of an HXK_FLAG_RO_WEIGHTS pack: the same buffer and range again, no extra memory.
     * Its shaders only load the static weight table through it (tools/helixsr-byof/ro_weights.py proves it). */
    for (unsigned s = 0; s < 27; s++)
    {
        const int pipe_idx = (int)(5u + s);
        if (!hxk_f4_alloc_set(pipe_idx, &hxk_live.set_net[s]))
            return false;
        const unsigned base = (s >= 11u && s < 24u) ? 2u : 0u;
        const VkDeviceSize off = l.win[base];
        const VkDeviceSize rng = l.win[base + 1] - l.win[base];
        for (uint32_t i = 0; i < hxk_live.meta[pipe_idx].nb; i++)
        {
            const uint32_t b = hxk_live.meta[pipe_idx].b[i].binding;
            if (b == 12u || b == 13u || b == 14u)
                hxk_f4_wbuf(hxk_live.set_net[s], b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.arena, off, rng);
        }
    }

    /* Stage 32 (SPV_OUT_SHAPE_22): [(odd<<1)|reset] */
    for (uint32_t combo = 0; combo < 4; combo++)
    {
        const unsigned odd = (combo >> 1) & 1u;
        const unsigned rst = combo & 1u;
        const unsigned e = rst ? 80u : 81u;
        const unsigned out_ids[11] = {e, 80, 1, 73, 74, 82 + odd, 84 + odd, 85 - odd, 75, 83 - odd, 86};
        VkDescriptorSet &set = hxk_live.set_out[combo];
        if (!hxk_f4_alloc_set(32, &set))
            return false;
        hxk_f4_wsamp(set, 0, 0, hxk_live.point);
        hxk_f4_wsamp(set, 0, 1, hxk_live.linear);
        for (unsigned k = 0; k < 11; k++)
        {
            const VkDescriptorType dt = (k >= 7u) ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            hxk_f4_wimg(set, 1u + k, dt, hxk_live.hybrid && k == 8 ? hxk_live.mid_view : hxk_f4_view(out_ids[k]));
        }
        hxk_f4_wbuf(set, 12, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.arena, l.win[0], l.win[1] - l.win[0]);
    }

    if (hxk_live.hybrid)
    {
        if (!hxk_f4_alloc_set(HXK_PIPE_EASU, &hxk_live.easu)) return false;
        hxk_f4_wimg(hxk_live.easu, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, hxk_live.mid_view, hxk_live.point);
        hxk_f4_wimg(hxk_live.easu, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, g_f4.dview[3]);
        for (int i = 0; i < HXK_SPATIAL; i++)
        {
            auto &p = hxk_live.spatial[i];
            if (!p.pipe) continue;
            if (!hxk_f4_alloc_set(&p.dsl, &p.set)) return false;
            /* Catmull-Rom's taps sit between texels: with the point sampler it is a wrong picture, not a sharper one */
            hxk_f4_wimg(p.set, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, hxk_live.mid_view,
                        i + 1 == HXK_FIN_CATMULL_ROM ? hxk_live.linear : hxk_live.point);
            hxk_f4_wimg(p.set, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, g_f4.dview[3]);
        }
        for (auto &p : hxk_live.ls1_pass)
            if (hxk_live.ls1 && !hxk_f4_alloc_set(&p.dsl, &p.set))
            {
                hxk_ls1_free_resources();
                hxk_ls1_drop("descriptor sets");
            }
        if (hxk_live.ls1)
        {
            const VkDescriptorType tex = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, img = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            const auto &p = hxk_live.ls1_pass;
            hxk_f4_wimg(p[0].set, 0, tex, hxk_live.mid_view, hxk_live.point);
            hxk_f4_wimg(p[0].set, 1, img, hxk_live.ls1_view[0]);
            hxk_f4_wbuf(p[1].set, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, hxk_live.const_ubo, 2048, 48);
            hxk_f4_wimg(p[1].set, 1, tex, hxk_live.ls1_view[0], hxk_live.point);
            hxk_f4_wimg(p[1].set, 2, img, hxk_live.ls1_view[1]);
            hxk_f4_wimg(p[2].set, 0, tex, hxk_live.mid_view, hxk_live.point);
            hxk_f4_wimg(p[2].set, 1, tex, hxk_live.ls1_view[1], hxk_live.linear);
            hxk_f4_wimg(p[2].set, 2, img, g_f4.dview[3]);
        }
        const int f = __atomic_load_n(&hxk_finish, __ATOMIC_ACQUIRE);
        F4L("K Hybrid finish: %s\n", hxk_live.ls1 ? "LS1 Performance (3 dispatches)"
                                     : f > HXK_FIN_EASU && f < HXK_FIN_LS1 && hxk_live.spatial[f - 1].pipe
                                         ? HXK_FIN_NAMES[f] : "EASU");
    }

    /* Stage 33 (hxk_par_copy): [slot] copy g_f4.ubo[slot]+512 (3328 B) -> arena[role[4].offset] */
    for (uint32_t slot = 0; slot < F4_RING; slot++)
    {
        if (!hxk_f4_alloc_set(HXK_PIPE_PAR, &hxk_live.set_par[slot]))
            return false;
        hxk_f4_wbuf(hxk_live.set_par[slot], 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, g_f4.ubo[slot], 512, 3328);
        hxk_f4_wbuf(hxk_live.set_par[slot], 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, hxk_live.arena, l.role[4].offset, 3328);
    }
    return true;
}

/* The last block's inputs, for the dump below. Written by the render thread, read once no block is taken. */
static struct
{
    uint32_t phase, reset;
    float jx, jy;
} hxk_last;

/* HXK_DUMP_FLAG: true while no new block may be taken. The caller has unpublished the chain by then; once the GPU ran the
 * last block, everything the network keeps (arena, exposure, histories) goes to one file, in this order:
 * "HXKD0002", u32 sections, u32 phase, u32 reset, u32 odd, f32 jitter x, y, then for each { char name[8]; u64 bytes; data }. */
static bool hxk_f4_dump_hold(void)
{
    static uint32_t tick = 0;
    static bool on = false;
    static uint64_t t0 = 0;
    struct stat st;
    if (!on)
    {
        if ((++tick & 63u) != 0u || !hxk_live.model.ready || stat(HXK_DUMP_FLAG, &st) != 0)
            return false;
        on = true;
        t0 = tsc();
        return true;
    }
    ps5vk_flush_cpu_cache((const void *)f4_marker(), 4);
    const uint64_t last = __atomic_load_n(&g_f4c.last_seq, __ATOMIC_ACQUIRE);
    const bool ran = (int32_t)(*f4_marker() - (uint32_t)last) >= 0;
    const uint64_t ns = TSC_NS(t0, tsc());
    if (__atomic_load_n(&g_f4_inflight, __ATOMIC_SEQ_CST) != 0 || ns < 300000000ull || (!ran && ns < 5000000000ull))
        return true;
    int rc = -1;
    if (ran && last >= hxk_live.origin)
    {
        const int fd = open(HXK_DUMP_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0777);
        bool ok = fd >= 0;
        const auto put = [&](const void *p, size_t n) {
            for (size_t at = 0; ok && at < n;)
            {
                const ssize_t k = write(fd, (const uint8_t *)p + at, n - at > (4u << 20) ? (4u << 20) : n - at);
                ok = k > 0;
                at += ok ? (size_t)k : 0u;
            }
        };
        const auto section = [&](const char *name, const void *p, uint64_t n) {
            char h[8] = {};
            snprintf(h, sizeof(h), "%s", name);
            ok = ok && p != nullptr;
            put(h, 8);
            put(&n, 8);
            if (ok)
                ps5vk_flush_cpu_cache(p, (size_t)n);
            put(p, (size_t)n);
        };
        const auto buffer = [&](const char *name, VmaAllocation a, uint64_t n) {
            VmaAllocationInfo i = {};
            vmaGetAllocationInfo(g_f4.va, a, &i);
            section(name, i.pMappedData, n);
        };
        const uint32_t head[4] = {12u, hxk_last.phase, hxk_last.reset, (uint32_t)((last - hxk_live.origin) & 1u)};
        const float jit[2] = {hxk_last.jx, hxk_last.jy};
        put("HXKD0002", 8);
        put(head, sizeof(head));
        put(jit, sizeof(jit));
        section("ubo", g_f4.ubo_map[last % F4_RING], 4096u);
        buffer("cubo", hxk_live.const_ubo_a, 2048u);
        buffer("arena", hxk_live.arena_a, hxk_live.model.h.layout.win[3]);
        buffer("sums", hxk_live.sums_a, hxk_expo_bytes(&hxk_live.model.h));
        buffer("reduced", hxk_live.reduced_a, hxk_expo_bytes(&hxk_live.model.h));
        static const char *const rows[7] = {"i80", "i81", "i82", "i83", "i84", "i85", "i86"};
        static const char *const tiled[7] = {"i80", "i81", "t82", "t83", "t84", "t85", "t86"}; /* raw 64 KiB tiles */
        const char *const *const names = hxk_live.tiled ? tiled : rows;
        for (unsigned i = 0; i < 7; i++)
        {
            VkMemoryRequirements req = {};
            vkGetImageMemoryRequirements(g_f4.dev, hxk_live.images[i], &req);
            void *p = nullptr;
            ok = ok && vmaMapMemory(g_f4.va, hxk_live.img_a[i], &p) == VK_SUCCESS;
            section(names[i], p, req.size);
            if (p)
                vmaUnmapMemory(g_f4.va, hxk_live.img_a[i]);
        }
        if (fd >= 0)
            close(fd);
        rc = ok ? 0 : 1;
    }
    unlink(HXK_DUMP_FLAG);
    F4L("HXK dump: block %llu phase %u, rc %d, %llu ms\n", (unsigned long long)last, hxk_last.phase, rc,
        (unsigned long long)(TSC_NS(t0, tsc()) / 1000000ull));
    on = false;
    return false;
}

static void hxk_f4_patch_ubo(uint8_t *u, uint32_t phase, float jx, float jy, bool reset)
{
    if (!(jx == jx)) jx = 0.0f;
    if (!(jy == jy)) jy = 0.0f;
    if (jx < -0.5f) jx = -0.5f; else if (jx > 0.5f) jx = 0.5f;
    if (jy < -0.5f) jy = -0.5f; else if (jy > 0.5f) jy = 0.5f;
    const uint32_t rval = reset ? 1u : 0u;
    const uint32_t p8 = phase & 7u;
    hxk_last = {p8, rval, jx, jy};
    /* ubo[3] at offset 0 (288 bytes) */
    memcpy(u, hxk_live.model.constants + 3 * 288, 288);
    hxk::word(u, 6, &jx);
    hxk::word(u, 7, &jy);
    hxk::word(u, 8, &rval);
    /* par at offset 512 (3328 bytes) */
    uint8_t *const par = u + 512;
    memcpy(par, hxk_live.model.constants + 5 * 288, 3328);
    const float cx = jx - 0.5f, cy = jy - 0.5f;
    uint8_t *const dst = par + 11 * 256;
    hxk::word(dst, 4, &cx);
    hxk::word(dst, 5, &cy);
    hxk::word(dst, 8, &rval);
    for (unsigned i = 3; i <= 7; i++)
        for (unsigned j = 0; j < 3; j++)
        {
            const uint32_t v = hxk_live.model.h.layout.shift[(i <= 5 ? i : 10 - i) - 3][p8][j];
            hxk::word(par + i * 256, j == 2 ? 44 : 14 + j, &v);
        }
    ps5vk_flush_cpu_cache(u, 4096u);
}

/* Scalar cache. Binding 14 lets the compiler read weights with scalar loads, which go through the scalar
 * data cache (GLK). ps5vk never invalidates it: its in-stream barrier is a RELEASE_MEM with GLV_INV | GL1_INV only, and
 * ps5vk_flush_cpu_cache is a CPU clflush. So after an upload or a model switch a line of whatever lived at that address
 * before could still be there. Every block of a read-only-weights chain therefore starts with this ACQUIRE_MEM, right
 * behind the opening barrier (all earlier GPU work is done by then). Every block, not only the first: the first one built
 * may never be taken, and one packet a frame costs nothing. The weights do not change while a chain lives.
 * These are the very words the game itself records in front of its TAA's output pass on the console
 * (tests/pm4_walk_test.cpp, k_dump_1701): GCR_CNTL 0x20380 = GLK_INV | GLV_INV | GL1_INV, SEQ 2. */
static const uint32_t k_hxk_scalar_inv[8] = {0xc0065800u, 0x80000000u, 0u, 0u, 0u, 0u, 0x19u, 0x00020380u};
static bool hxk_f4_ro_weights(void)
{
    return (hxk_live.model.h.flags & HXK_FLAG_RO_WEIGHTS) != 0;
}

static int hxk_f4_record_slot(VkCommandBuffer cmd, uint64_t seq, f4_slot &s)
{
    const uint32_t slot = (uint32_t)(seq % F4_RING);
    const uint64_t n = seq - hxk_live.origin;
    if (n > 0 && __atomic_exchange_n(&hxk_live.need_reset, 0u, __ATOMIC_ACQ_REL) != 0u)
        hxk_live.reset_seq = seq;
    const uint32_t odd = (uint32_t)(n & 1u);
    const bool expose = (odd == 0u);
    const bool reset = (n == 0u) || (seq == hxk_live.reset_seq);
    const uint32_t phase = (uint32_t)((seq - hxk_live.reset_seq) % 8u);
    const uint32_t combo = (odd << 1) | (reset ? 1u : 0u);
    s.hx_phase = phase;
    s.hxk_reset = reset;
    s.hxk_origin = (n == 0u);

    const HxkLayout &l = hxk_live.model.h.layout;
    static const hxk::Push zero_push = {};
    int ndisp = 0;

    /* 1. Copy ring-slot 3328-byte parameter block into arena[role[4].offset] */
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[HXK_PIPE_PAR]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[HXK_PIPE_PAR], 0, 1,
                            &hxk_live.set_par[slot], 0, nullptr);
    vkCmdDispatch(cmd, 13, 1, 1);
    ndisp++;

    /* 2. Auto-exposure on even feature frames */
    if (expose)
    {
        const uint32_t gx[3] = {l.expo, 1u, 1u};
        for (int st = 0; st < 3; st++)
        {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[st]);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[st], 0, 1,
                                    &hxk_live.set_expo[st], 0, nullptr);
            if (hxk_live.meta[st].has_push)
                vkCmdPushConstants(cmd, g_f4.pl[st], VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hxk::Push), &zero_push);
            vkCmdDispatch(cmd, gx[st], 1, 1);
            ndisp++;
        }
    }

    /* 3. Input stage (stage 3) */
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[3]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[3], 0, 1,
                            &hxk_live.set_input[slot][combo], 0, nullptr);
    if (hxk_live.meta[3].has_push)
        vkCmdPushConstants(cmd, g_f4.pl[3], VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hxk::Push), &zero_push);
    vkCmdDispatch(cmd, l.in_x, l.in_y, 1);
    ndisp++;

    /* 4. 28 network stages (stages 5..32) */
    for (unsigned j = 0; j < 28u; j++)
    {
        const int pipe_idx = (int)(5u + j);
        const VkDescriptorSet set = (j == 27u) ? hxk_live.set_out[combo] : hxk_live.set_net[j];
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[pipe_idx]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[pipe_idx], 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, g_f4.pl[pipe_idx], VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hxk::Push),
                           &hxk_live.model.push[j]);
        vkCmdDispatch(cmd, l.grid[phase][j][0], l.grid[phase][j][1], 1);
        ndisp++;
    }

    /* 5. Copy current exposure -> previous exposure (stage 4) */
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[4]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[4], 0, 1, &hxk_live.set_keep, 0, nullptr);
    if (hxk_live.meta[4].has_push)
        vkCmdPushConstants(cmd, g_f4.pl[4], VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hxk::Push), &zero_push);
    vkCmdDispatch(cmd, 1, 1, 1);
    ndisp++;

    // The same queue and ps5vk dispatch fences order the shared image across ring slots.
    if (hxk_live.hybrid && hxk_live.ls1)
    {
        static const uint32_t groups[3][2] = {{320, 180}, {160, 90}, {480, 270}};
        for (int i = 0; i < 3; i++)
        {
            const auto &p = hxk_live.ls1_pass[i];
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pl, 0, 1, &p.set, 0, nullptr);
            vkCmdDispatch(cmd, groups[i][0], groups[i][1], 1);
            ++ndisp;
        }
    }
    else if (hxk_live.hybrid)
    {
        const struct { int32_t iw, ih, ow, oh; float sharp, anti_ring; } pc =
            {2560, 1440, 3840, 2160, 0.65f, 1.0f};
        static_assert(sizeof(pc) == 24, "EASU push ABI");
        /* Read once a block. LS1 picked but not in this chain, or a finish without a pipeline: EASU */
        const int f = __atomic_load_n(&hxk_finish, __ATOMIC_ACQUIRE);
        const bool spatial = f > HXK_FIN_EASU && f < HXK_FIN_LS1 && hxk_live.spatial[f - 1].pipe;
        VkPipelineLayout pl = spatial ? hxk_live.spatial[f - 1].pl : g_f4.pl[HXK_PIPE_EASU];
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                          spatial ? hxk_live.spatial[f - 1].pipe : g_f4.pipe[HXK_PIPE_EASU]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1,
                                spatial ? &hxk_live.spatial[f - 1].set : &hxk_live.easu, 0, nullptr);
        vkCmdPushConstants(cmd, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, 480, 270, 1);
        ++ndisp;
    }
    return ndisp;
}
