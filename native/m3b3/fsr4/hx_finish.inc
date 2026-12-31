// SPDX-License-Identifier: GPL-3.0-only
// The last step of a chain whose network writes 2560x1440 while the game's output is 3840x2160: K Hybrid
// (helixsr_k_f4.inc) and HELIXSR E FAST (helixsr_byof.inc). Each keeps its own hx_finish, its own switches and its own
// default. Nothing here reads a switch of either.
//   - the network's output is pointed at `mid`, a 2560x1440 RGBA16F image;
//   - six single-pass filters read it and write the game's output, over five pipelines (Bilinear is Catmull-Rom's,
//     anti_ring 0: one linear tap). A chain has all six, so a pick runs from the next block that is built. `base` is
//     the one the chain cannot run without: it also runs for a filter that did not compile;
//   - LS1 Performance (3 passes, the user's own HXLS1001 pack) needs HXK_LS1_BYTES more, so it is part of the load.
// The chain's guard counts Wave32 dispatches: the shaders carry the 0x4832 generator tag when the model pack does.
#pragma once
#include "hxk_bundle.h"
#include "hxk_easu_spv.h"
#include "hxk_ls1_spv.h"
#include "hxk_spatial_spv.h"
#include "ls1_byof.h"

enum HxFinishKind
{
    HX_FIN_EASU,
    HX_FIN_LANCZOS2_AR,
    HX_FIN_CATMULL_ROM,
    HX_FIN_JINC2_AR,
    HX_FIN_CR_SHARP,
    HX_FIN_LS1,
    HX_FIN_BILINEAR, /* same pipeline and linear sampler as Catmull-Rom */
    HX_FIN_COUNT
};
static constexpr int HX_SPATIAL = HX_FIN_LS1; /* EASU (hxk_easu_spv.h), then hxk_spatial_spv.h's four */
static constexpr int HX_SPATIAL_SETS = HX_SPATIAL - 1; // CR-SHARP shares Catmull-Rom bindings
static const char *const HX_FIN_NAMES[HX_FIN_COUNT] = {"EASU", "Lanczos2-AR", "Catmull-Rom", "Jinc2-AR", "CR-SHARP", "LS1", "Bilinear"};

/* The user's LS1 pack (tools/helixsr-byof/pack_ls1.py) and its sharpness: the same for both upscalers */
#define HXK_LS1_FLAG "/data/ps5-fg-hxk-ls1"
#define HXK_LS1_PACK "/data/ps5-lsfg/ls1.pack"
static int hx_ls1_sharpness(void) /* 1 + sharpness */
{
    static const char *const sharp[ls1::SHARPNESS] = {HXK_LS1_FLAG "-sharp0", HXK_LS1_FLAG "-sharp1", HXK_LS1_FLAG "-sharp2",
                                                      HXK_LS1_FLAG "-sharp3", HXK_LS1_FLAG "-sharp4"};
    for (int i = 0; i < (int)ls1::SHARPNESS; i++)
        if (sw_on(sharp[i]))
            return i + 1;
    return 3;
}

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

struct hx_finish_pass
{
    VkDescriptorSetLayout dsl;
    VkPipelineLayout pl;
    VkPipeline pipe;
    VkDescriptorSet set; /* the variant pool's */
};
struct hx_finish
{
    bool on;     /* this chain ends here */
    bool wave32; /* the model pack's shaders are Wave32: tag these too */
    bool ls1;    /* LS1's passes are part of this chain */
    int base;    /* HX_FIN_*, below HX_FIN_LS1 */
    int built;   /* spatial pipelines tried: the base, then the others in order */
    int ls1_built;
    uint64_t ls1_charge;
    VkSampler point, linear;
    VkImage mid;
    VmaAllocation mid_a;
    VkImageView mid_view;
    hx_finish_pass spatial[HX_SPATIAL]; /* one that did not compile stays null: the base runs for it */
    hx_finish_pass ls1_pass[3];         /* 0 tone map to RGBA8, 1 the user's network, 2 residual composite */
    VkImage ls1_img[2];                 /* RGBA8 2560x1440, R16F residual 5120x2880 */
    VmaAllocation ls1_img_a[2];
    VkImageView ls1_view[2];
    VkBuffer ls1_cb; /* the network's 48 bytes */
    VmaAllocation ls1_cb_a;
};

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

static bool hxk_f4_alloc_set(const VkDescriptorSetLayout *dsl, VkDescriptorSet *out)
{
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = g_f4.dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = dsl;
    return vkAllocateDescriptorSets(g_f4.dev, &ai, out) == VK_SUCCESS;
}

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

/* The load's first step. ls1: the pack was good and its memory is part of the chain's reservation */
static void hx_finish_begin(hx_finish &f, bool on, int base, bool ls1)
{
    f.on = on;
    f.base = base;
    f.ls1 = on && ls1;
    f.built = f.ls1_built = 0;
}

static void hx_finish_free_pass(hx_finish_pass &p)
{
    if (p.pipe) vkDestroyPipeline(g_f4.dev, p.pipe, nullptr);
    if (p.pl) vkDestroyPipelineLayout(g_f4.dev, p.pl, nullptr);
    if (p.dsl) vkDestroyDescriptorSetLayout(g_f4.dev, p.dsl, nullptr);
    p = {}; // sets belong to the variant pool
}
/* everything LS1 has; the filters stay */
static void hx_finish_ls1_free(hx_finish &f)
{
    for (int i = 0; i < 2; i++)
    {
        if (f.ls1_view[i]) vkDestroyImageView(g_f4.dev, f.ls1_view[i], nullptr);
        if (f.ls1_img[i]) vmaDestroyImage(g_f4.va, f.ls1_img[i], f.ls1_img_a[i]);
        f.ls1_view[i] = VK_NULL_HANDLE;
        f.ls1_img[i] = VK_NULL_HANDLE;
        f.ls1_img_a[i] = VK_NULL_HANDLE;
    }
    if (f.ls1_cb) vmaDestroyBuffer(g_f4.va, f.ls1_cb, f.ls1_cb_a);
    f.ls1_cb = VK_NULL_HANDLE;
    f.ls1_cb_a = VK_NULL_HANDLE;
    for (auto &p : f.ls1_pass)
        hx_finish_free_pass(p);
    f.ls1 = false;
    f.ls1_built = 0;
    g_f4.bytes -= f.ls1_charge;
    f.ls1_charge = 0;
}
static void hx_finish_free(hx_finish &f)
{
    hx_finish_ls1_free(f);
    for (auto &p : f.spatial)
        hx_finish_free_pass(p);
    if (f.mid_view) vkDestroyImageView(g_f4.dev, f.mid_view, nullptr);
    if (f.mid) vmaDestroyImage(g_f4.va, f.mid, f.mid_a);
    if (f.point) vkDestroySampler(g_f4.dev, f.point, nullptr);
    if (f.linear) vkDestroySampler(g_f4.dev, f.linear, nullptr);
    f = {};
}

/* The network comes from the user's pack, checked again here, the two wrappers from hxk_ls1_spv.h. */
static bool hx_finish_ls1_compile(hx_finish &f, int pass, int sharpness)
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
        if (sharpness >= 0 && !pack.verify(HXK_LS1_PACK))
            code = pack.load((uint32_t)sharpness, &words);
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
    if (f.wave32)
        code[2] = 0x4832u;
    auto &p = f.ls1_pass[pass];
    const bool ok = hxk_f4_compile_to(&p.dsl, &p.pl, &p.pipe, names[pass], code, words, meta, 0u);
    free(code);
    return ok;
}

/* the filters: one interface, EASU's bindings and push constants */
static bool hx_finish_spatial_compile(hx_finish &f, int kind)
{
    static const char *const names[HX_SPATIAL] = {"easu_4k_fp32", "lanczos2ar", "catmullrom", "jinc2ar", "crsharp"};
    HxkStageMeta meta = {};
    meta.nb = 2;
    meta.b[0] = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    meta.b[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1};
    meta.has_push = true;
    const uint32_t words = kind == HX_FIN_EASU ? g_hxk_easu_spv_words[0] : g_hxk_spatial_spv_words[kind - 1];
    uint32_t *code = (uint32_t *)malloc(words * 4u);
    if (!code) return false;
    bool ok = spv_inflate::unpack(kind == HX_FIN_EASU ? g_hxk_easu_spv_packed[0] : g_hxk_spatial_spv_packed[kind - 1],
                                  (uint8_t *)code, words * 4u);
    if (ok)
    {
        if (f.wave32) code[2] = 0x4832u;
        auto &p = f.spatial[kind];
        ok = hxk_f4_compile_to(&p.dsl, &p.pl, &p.pipe, names[kind], code, words, meta, 24u);
        if (!ok) hx_finish_free_pass(p);
    }
    free(code);
    return ok;
}

/* One pipeline a call: the base, the other filters, LS1's three */
enum HxFinishStep
{
    HX_FS_FAILED,     /* the base did not compile: no chain */
    HX_FS_MORE,       /* call again */
    HX_FS_DONE,
    HX_FS_LS1_FAILED, /* done, without LS1: its memory is free again and the base runs */
};
static HxFinishStep hx_finish_compile(hx_finish &f, int sharpness)
{
    if (f.built < HX_SPATIAL)
    {
        const int n = f.built++, kind = n == 0 ? f.base : n <= f.base ? n - 1 : n;
        if (!hx_finish_spatial_compile(f, kind))
        {
            if (kind == f.base)
                return HX_FS_FAILED;
            F4L("1440p to 4K finish: %s did not compile - %s in its place\n", HX_FIN_NAMES[kind], HX_FIN_NAMES[f.base]);
        }
        return f.built < HX_SPATIAL || f.ls1 ? HX_FS_MORE : HX_FS_DONE;
    }
    if (!f.ls1)
        return HX_FS_DONE;
    if (!hx_finish_ls1_compile(f, f.ls1_built, sharpness))
    {
        hx_finish_ls1_free(f);
        return HX_FS_LS1_FAILED;
    }
    return ++f.ls1_built < 3 ? HX_FS_MORE : HX_FS_DONE;
}

/* the samplers and the network's output image, inside the chain's reservation. false: no chain */
static bool hx_finish_mid(hx_finish &f, const char *name)
{
    VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.magFilter = sc.minFilter = VK_FILTER_NEAREST;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sc.maxLod = VK_LOD_CLAMP_NONE;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &f.point) != VK_SUCCESS)
    {
        f.point = VK_NULL_HANDLE;
        return false;
    }
    sc.magFilter = sc.minFilter = VK_FILTER_LINEAR;
    sc.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &f.linear) != VK_SUCCESS)
    {
        f.linear = VK_NULL_HANDLE;
        return false;
    }
    return f4_image(2560, 1440, VK_FORMAT_R16G16B16A16_SFLOAT, true, true, &f.mid, &f.mid_a, &f.mid_view, name,
                    VK_NULL_HANDLE, true);
}
/* LS1's images and constants, inside the reservation too. false: all of LS1 is freed, the base runs */
static bool hx_finish_ls1_memory(hx_finish &f)
{
    const uint64_t before = g_f4.bytes;
    void *cb = nullptr;
    const bool ok =
        f4_image(2560, 1440, VK_FORMAT_R8G8B8A8_UNORM, true, true, &f.ls1_img[0], &f.ls1_img_a[0], &f.ls1_view[0],
                 "LS1 input", VK_NULL_HANDLE, true) &&
        f4_image(5120, 2880, VK_FORMAT_R16_SFLOAT, true, true, &f.ls1_img[1], &f.ls1_img_a[1], &f.ls1_view[1],
                 "LS1 residual", VK_NULL_HANDLE, true) &&
        f4_buffer(256u, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &f.ls1_cb, &f.ls1_cb_a, &cb, "LS1 constants", true);
    f.ls1_charge = g_f4.bytes - before;
    if (!ok)
    {
        hx_finish_ls1_free(f);
        return false;
    }
    /* sizes in and render, {unused x2, HDR input off, unused}, output size */
    static const uint32_t words[12] = {2560, 1440, 2560, 1440, 0, 0, 0, 0, 3840, 2160, 0, 0};
    memset(cb, 0, 256u);
    memcpy(cb, words, sizeof(words));
    ps5vk_flush_cpu_cache(cb, 256u);
    return true;
}

/* false: no chain. LS1 alone refused: f.ls1 is false afterwards */
static bool hx_finish_sets(hx_finish &f)
{
    const VkDescriptorType tex = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, img = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    for (int i = 0; i < HX_SPATIAL; i++)
    {
        auto &p = f.spatial[i];
        if (!p.pipe) continue;
        // Identically defined layouts and linear taps. If CR failed, allocate its slot here.
        if (i == HX_FIN_CR_SHARP && f.spatial[HX_FIN_CATMULL_ROM].pipe)
        {
            p.set = f.spatial[HX_FIN_CATMULL_ROM].set;
            continue;
        }
        if (!hxk_f4_alloc_set(&p.dsl, &p.set)) return false;
        /* Catmull-Rom's taps sit between texels: with the point sampler it is a wrong picture, not a sharper one */
        hxk_f4_wimg(p.set, 0, tex, f.mid_view, (i == HX_FIN_CATMULL_ROM || i == HX_FIN_CR_SHARP) ? f.linear : f.point);
        hxk_f4_wimg(p.set, 1, img, g_f4.dview[3]);
    }
    if (!f.ls1)
        return true;
    for (auto &p : f.ls1_pass)
        if (!hxk_f4_alloc_set(&p.dsl, &p.set))
        {
            hx_finish_ls1_free(f);
            return true;
        }
    const auto &p = f.ls1_pass;
    hxk_f4_wimg(p[0].set, 0, tex, f.mid_view, f.point);
    hxk_f4_wimg(p[0].set, 1, img, f.ls1_view[0]);
    hxk_f4_wbuf(p[1].set, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, f.ls1_cb, 0, 48);
    hxk_f4_wimg(p[1].set, 1, tex, f.ls1_view[0], f.point);
    hxk_f4_wimg(p[1].set, 2, img, f.ls1_view[1]);
    hxk_f4_wimg(p[2].set, 0, tex, f.mid_view, f.point);
    hxk_f4_wimg(p[2].set, 1, tex, f.ls1_view[1], f.linear);
    hxk_f4_wimg(p[2].set, 2, img, g_f4.dview[3]);
    return true;
}

/* the filter that runs for a pick: LS1 picked but not in this chain, or a filter without a pipeline, is the base */
static int hx_finish_kind(const hx_finish &f, int pick)
{
    if (pick == HX_FIN_BILINEAR && f.spatial[HX_FIN_CATMULL_ROM].pipe) return pick;
    return pick >= 0 && pick < HX_SPATIAL && f.spatial[pick].pipe ? pick : f.base;
}
static const char *hx_finish_name(const hx_finish &f, int pick)
{
    return f.ls1 ? "LS1 Performance (3 dispatches)" : HX_FIN_NAMES[hx_finish_kind(f, pick)];
}
/* the block's last dispatches; returns how many */
static int hx_finish_record(VkCommandBuffer cmd, const hx_finish &f, int pick)
{
    if (f.ls1)
    {
        static const uint32_t groups[3][2] = {{320, 180}, {160, 90}, {480, 270}};
        for (int i = 0; i < 3; i++)
        {
            const auto &p = f.ls1_pass[i];
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pl, 0, 1, &p.set, 0, nullptr);
            vkCmdDispatch(cmd, groups[i][0], groups[i][1], 1);
        }
        return 3;
    }
    const int kind = hx_finish_kind(f, pick);
    const bool linear = kind == HX_FIN_BILINEAR;
    const struct { int32_t iw, ih, ow, oh; float sharp, anti_ring; } pc =
        {2560, 1440, 3840, 2160, 0.65f, linear ? 0.0f : 1.0f};
    static_assert(sizeof(pc) == 24, "EASU push ABI");
    const auto &p = f.spatial[linear ? HX_FIN_CATMULL_ROM : kind];
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pl, 0, 1, &p.set, 0, nullptr);
    vkCmdPushConstants(cmd, p.pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, 480, 270, 1);
    return 1;
}
