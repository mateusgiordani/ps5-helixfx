// SPDX-License-Identifier: GPL-3.0-only
// Bring-Your-Own-File (BYOF) HelixSR Model E runtime for ViceFX F4.
// Loads user-supplied HXPS5B01 bundles from /data/helixsr/model-e-<lw>x<lh>-<ow>x<oh>.hxbin.
// Zero model weights or SPIR-V shaders are embedded in this source or the compiled ELF.
#include "hx_bundle.h"
#if G6_HX_FAST
#include "hx_finish.inc"
#endif

#define HX_BYOF_DIR "/data/helixsr"
#define HX_BYOF_FLAG "/data/ps5-fg-upscaler-helixsr"


struct HxByofPair
{
    const char *name;
    const char *what;
    uint32_t lw, lh, ow, oh;
    bool present;
    uint32_t vram_bytes;
    uint32_t n_pipes;
};

static HxByofPair g_hx_pairs[] = {
    {"HX_1440q", "1080p -> 1440p (BYOF)", 1920, 1080, 2560, 1440, false, 0, 0},
    {"HX_1440p", "720p -> 1440p (BYOF)", 1280, 720, 2560, 1440, false, 0, 0},
    {"HX_1440aa", "1440p native AA (BYOF)", 2560, 1440, 2560, 1440, false, 0, 0},
    {"HX_4k1440", "1440p -> 4K (BYOF)", 2560, 1440, 3840, 2160, false, 0, 0},
    {"HX_4k1080", "1080p -> 4K (BYOF)", 1920, 1080, 3840, 2160, false, 0, 0},
    {"HX_4k720", "720p -> 4K (BYOF)", 1280, 720, 3840, 2160, false, 0, 0},
};

static_assert(sizeof(g_hx_pairs) / sizeof(g_hx_pairs[0]) == HX_BYOF_PAIRS, "BYOF table size");
static unsigned hx_present_mask = 0;

static struct
{
    /* The bundle while a chain is built: its tables in hx_tables, its blob read in parts (f4_stream.h) */
    f4_stream file;
    uint64_t blob_at;
    HxBundleView view;
    bool loaded;
    /* Runtime metadata copied out of the tables, for the chain's life */
    uint32_t n_buffers;
    uint32_t buf_ids[HX_MAX_BUFFERS];
    uint32_t n_images;
    uint32_t img_ids[HX_MAX_IMAGES];
    uint32_t n_dispatches;
    HxBinDispatch dispatches[HX_MAX_DISPATCHES];
    HxBinPlan plans[HX_MAX_PLANS];
    alignas(16) uint8_t templates[HX_MAX_PLANS][HX_UBO_BYTES];
    /* GPU resources owned by the active HelixSR chain */
    VkBuffer buffers[HX_MAX_RES_ID];
    VmaAllocation ba[HX_MAX_RES_ID];
    VkImage images[HX_MAX_RES_ID];
    VmaAllocation ia[HX_MAX_RES_ID];
    VkImageView views[HX_MAX_RES_ID];
    VkSampler nearest;
    VkDescriptorSet sets[F4_RING][HX_MAX_PASSES_PER_FRAME];
    VkDescriptorSet initial[HX_MAX_PASSES_PER_FRAME];
    uint64_t origin;
    uint32_t initial_retries;
    bool initial_logged;
    char last_err[128];
#if G6_HX_STABILITY
    VkImage filter_image;
    VmaAllocation filter_alloc;
    VkImageView filter_view;
    VkDescriptorSet filter_sets[F4_RING];
#endif
#if G6_HX_DF
    /* hx_df.inc: 0 HelixSR's colour input, 1 and 2 the history (by the block's parity); one set per ring slot */
    VkImage df_image[3];
    VmaAllocation df_alloc[3];
    VkImageView df_view[3];
    VkDescriptorSet df_sets[F4_RING];
    uint32_t df_gx, df_gy; /* dispatch grid (lw/lh cached: hx_byof_close_file zeroes hx_live.view) */
    float df_scale;        /* output width / render width, cached with it: 3 for 720p to 4K, 2, 1.33 */
    bool df_fits; /* the load: the pool holds the chain's sets and the pass's */
    bool df_on;   /* the pass runs in this chain's blocks */
#endif
#if G6_HX_FAST
    hx_finish fin; /* HELIXSR E FAST at Output 4K (hx_fast.inc); never on for HELIXSR E */
#endif
} hx_live;
alignas(16) static uint8_t hx_tables[HX_MAX_TABLE_BYTES]; /* hx_live.view points into it */
#include "hx_df.inc"
#if G6_HX_STABILITY
#include "hx_filter_spv.h"
static bool hx_filter_ready;
static bool hx_filter_pair(unsigned w, unsigned h, unsigned ow, unsigned oh)
{
    return w == 1280 && h == 720 && ow == 2560 && oh == 1440;
}

static bool hx_filter_descriptors(uint32_t i)
{
    VkDescriptorSetAllocateInfo ai = {};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = g_f4.dpool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &g_f4.dsl[F4_PIPE_EXP];
    if (vkAllocateDescriptorSets(g_f4.dev, &ai, &hx_live.filter_sets[i]) != VK_SUCCESS)
        return false;
    VkDescriptorBufferInfo bi = {g_f4.ubo[i], HX_UBO_BYTES, 16};
    VkDescriptorImageInfo images[2] = {};
    images[0].imageView = g_f4.dview[2];
    images[1].imageView = hx_live.filter_view;
    images[0].imageLayout = images[1].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkWriteDescriptorSet writes[3] = {};
    for (unsigned j = 0; j < 3; ++j)
    {
        auto &w = writes[j];
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = hx_live.filter_sets[i];
        w.dstBinding = j;
        w.descriptorCount = 1;
        w.descriptorType = j == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
                           j == 1 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        if (j) w.pImageInfo = &images[j-1];
        else w.pBufferInfo = &bi;
    }
    vkUpdateDescriptorSets(g_f4.dev, 3, writes, 0, nullptr);
    return true;
}
#endif

#include "hx_fast.inc"
/* Probe /data/helixsr/ for valid HXPS5B01 headers at module startup (reads 88 B per file). */
static void hx_byof_probe(void)
{
    int found = 0;
    for (int i = 0; i < HX_BYOF_PAIRS; i++)
    {
        HxByofPair &P = g_hx_pairs[i];
        P.present = false;
        P.vram_bytes = 0;
        P.n_pipes = 0;
        char path[160];
        hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, P.lw, P.lh, P.ow, P.oh);
        const int fd = open(path, O_RDONLY);
        if (fd < 0)
            continue;
        struct stat st = {};
        HxBundleHeader hdr = {};
        char err[96] = {};
        size_t expected = 0;
        const bool ok = fstat(fd, &st) == 0 && st.st_size >= (off_t)sizeof(hdr) &&
                        f4_read_exact(fd, &hdr, sizeof(hdr)) &&
                        hx_bundle_check_header(hdr, &expected, err, sizeof(err)) &&
                        (size_t)st.st_size == expected &&
                        hdr.lw == P.lw && hdr.lh == P.lh && hdr.ow == P.ow && hdr.oh == P.oh;
        close(fd);
        if (ok)
        {
            P.present = true;
            P.vram_bytes = hdr.vram_bytes;
            P.n_pipes = hdr.n_pipes;
            found++;
            F4L("HelixSR BYOF: found %s (%u pipelines, ~%.1f MiB VRAM, %.2f MiB file)\n", path, hdr.n_pipes,
                (double)hdr.vram_bytes / 1048576.0, (double)st.st_size / 1048576.0);
        }
        else
        {
            F4L("HelixSR BYOF: skipped %s (%s)\n", path, err[0] ? err : "size/dimension mismatch");
        }
    }
    unsigned mask = 0;
    for (int i = 0; i < HX_BYOF_PAIRS; ++i)
        if (g_hx_pairs[i].present)
            mask |= 1u << i;
    __atomic_store_n(&hx_present_mask, mask, __ATOMIC_RELEASE);
    if (found == 0)
        F4L("HelixSR BYOF: no .hxbin bundles found in %s (drop model-e-1920x1080-2560x1440.hxbin there)\n",
            HX_BYOF_DIR);
}

static bool hx_byof_any_present(void)
{
    return __atomic_load_n(&hx_present_mask, __ATOMIC_ACQUIRE) != 0;
}

static const char *hx_byof_pairs_help(unsigned out_h)
{
    static char text[80];
    const unsigned mask = __atomic_load_n(&hx_present_mask, __ATOMIC_ACQUIRE);
    if (!mask)
        return "Install a .hxbin in /data/helixsr/ before launch.";
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        int n = snprintf(text, sizeof(text), "HELIXSR E %up input:", out_h);
        bool any = false;
        for (int i = 0; i < HX_BYOF_PAIRS; ++i)
        {
            const auto &p = g_hx_pairs[i];
            if (!(mask & (1u << i)) || p.oh != out_h)
                continue;
            n += snprintf(text + n, sizeof(text) - n, "%s%up", any ? "/" : " ", p.lh);
            any = true;
        }
        if (any)
            return text;
        out_h = out_h == 2160 ? 1440 : 2160;
    }
    return "No matching output.";
}

static void hx_byof_free_file(void)
{
    f4_stream_close(&hx_live.file);
    hx_live.loaded = false;
    memset(&hx_live.view, 0, sizeof(hx_live.view));
}

static void hx_byof_release(void)
{
#if G6_HX_FAST
    hx_finish_free(hx_live.fin);
#endif
#if G6_HX_DF
    hx_df_release(); /* before the memset below: it destroys what the memset forgets */
#endif
    hx_byof_free_file();
    for (uint32_t i = 0; i < hx_live.n_buffers; i++)
    {
        const uint32_t id = hx_live.buf_ids[i];
        if (id < HX_MAX_RES_ID && hx_live.buffers[id])
            vmaDestroyBuffer(g_f4.va, hx_live.buffers[id], hx_live.ba[id]);
    }
    for (uint32_t i = 0; i < hx_live.n_images; i++)
    {
        const uint32_t id = hx_live.img_ids[i];
        if (id < HX_MAX_RES_ID)
        {
            if (hx_live.views[id])
                vkDestroyImageView(g_f4.dev, hx_live.views[id], nullptr);
            if (hx_live.images[id])
                vmaDestroyImage(g_f4.va, hx_live.images[id], hx_live.ia[id]);
        }
    }
#if G6_HX_STABILITY
    if (hx_live.filter_view)
        vkDestroyImageView(g_f4.dev, hx_live.filter_view, nullptr);
    if (hx_live.filter_image)
        vmaDestroyImage(g_f4.va, hx_live.filter_image, hx_live.filter_alloc);
#endif
    if (hx_live.nearest)
        vkDestroySampler(g_f4.dev, hx_live.nearest, nullptr);
    memset(&hx_live, 0, sizeof(hx_live));
}

/* probed_vram: what the header said at module start, which the chain's memory was reserved for */
static bool hx_byof_load_file(uint32_t lw, uint32_t lh, uint32_t ow, uint32_t oh, uint32_t probed_vram)
{
    hx_byof_free_file();
    char path[160];
    hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, lw, lh, ow, oh);
    const auto refuse = [&](const char *why) {
        snprintf(hx_live.last_err, sizeof(hx_live.last_err), "%s", why);
        F4L("HelixSR BYOF: %s: %s\n", path, why);
        hx_byof_free_file();
        return false;
    };
    f4_stream &f = hx_live.file;
    if (!f4_stream_open(&f, path))
        return refuse("model file missing");
    HxBundleHeader hdr = {};
    char err[96] = {};
    size_t expected = 0;
    if (f.size < sizeof(hdr) || !f4_stream_read(&f, 0, &hdr, sizeof(hdr)))
        return refuse("model file too short");
    if (!hx_bundle_check_header(hdr, &expected, err, sizeof(err)))
        return refuse(err);
    if (f.size != expected)
        return refuse("model file incomplete");
    if (hdr.lw != lw || hdr.lh != lh || hdr.ow != ow || hdr.oh != oh)
        return refuse("model made for another size");
    if (hdr.vram_bytes != probed_vram)
        return refuse("model changed, restart the game");
    const size_t tables = expected - hdr.blob_bytes; /* at most HX_MAX_TABLE_BYTES: the header's counts are checked */
    uint64_t sum = 14695981039346656037ull;
    memcpy(hx_tables, &hdr, sizeof(hdr));
    if (tables > sizeof(hx_tables) ||
        !f4_stream_read(&f, sizeof(hdr), hx_tables + sizeof(hdr), tables - sizeof(hdr), &sum) ||
        !f4_stream_read(&f, tables, nullptr, hdr.blob_bytes, &sum))
        return refuse("model file read error");
    if (sum != hdr.payload_fnv64)
        return refuse("model file damaged (checksum)");
    HxBundleView v = {};
    if (!hx_bundle_parse_tables(hx_tables, &v, false, err, sizeof(err)))
        return refuse(err);
    bool filter = false;
#if G6_HX_STABILITY
    filter = hx_filter_ready && hx_filter_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh);
#endif
    if (!hx_bundle_fits_pool(v, F4_RING, filter))
        return refuse("descriptor pool capacity exceeded");
#if G6_HX_FAST
    if (hx_live.fin.on)
    {
        if (hx_live.fin.ls1 && !hx_bundle_fits_pool_finish(v, F4_RING, filter, false, HX_SPATIAL_SETS, true))
            hx_fast_ls1_drop("no room for its descriptor sets");
        if (!hx_bundle_fits_pool_finish(v, F4_RING, filter, false, HX_SPATIAL_SETS, false))
            return refuse("descriptor pool capacity exceeded");
    }
#endif
#if G6_HX_DF
    /* the dark-spot fix only where the chain's own sets leave room for its 8: never a reason to refuse the chain */
    hx_live.df_fits = hx_df_ready && hx_df_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh) &&
                      hx_bundle_fits_pool_passes(v, F4_RING, filter, true);
#if G6_HX_FAST
    if (hx_live.fin.on)
        hx_live.df_fits = hx_live.df_fits &&
                          hx_bundle_fits_pool_finish(v, F4_RING, filter, true, HX_SPATIAL_SETS, hx_live.fin.ls1);
#endif
#endif
    hx_live.blob_at = tables;
    hx_live.view = v;
    hx_live.loaded = true;
    F4L("HelixSR BYOF: loaded & verified %s (%u pipelines, %u buffers, %u images, %u dispatches)\n", path,
        v.hdr.n_pipes, v.hdr.n_buffers, v.hdr.n_images, v.hdr.n_dispatches);
    return true;
}

/* pipeline k's SPIR-V, until the next call */
static const uint32_t *hx_byof_spirv(uint32_t k)
{
    if (!hx_live.loaded || k >= hx_live.view.hdr.n_pipes)
        return nullptr;
    const HxBinPipe &p = hx_live.view.pipes[k];
    const uint32_t *const w = reinterpret_cast<const uint32_t *>(
        f4_stream_part(&hx_live.file, hx_live.blob_at + p.spv_off, (size_t)p.spv_words * 4u));
    return w && w[0] == HX_SPV_MAGIC ? w : nullptr;
}

static bool hx_byof_resources(void)
{
    hx_live.last_err[0] = 0; /* still empty on a false return: it was memory */
    if (!hx_live.loaded)
        return false;
    const HxBundleView &v = hx_live.view;
    VkSamplerCreateInfo sc = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(g_f4.dev, &sc, nullptr, &hx_live.nearest) != VK_SUCCESS)
        return false;

    hx_live.n_buffers = v.hdr.n_buffers;
    for (uint32_t i = 0; i < v.hdr.n_buffers; i++)
    {
        const HxBinBuffer &b = v.buffers[i];
        hx_live.buf_ids[i] = b.id;
        void *ptr = nullptr;
        if (!f4_buffer(b.size, b.usage, &hx_live.buffers[b.id], &hx_live.ba[b.id], &ptr, "HelixSR buffer"))
            return false;
        if (b.data_off != HX_NO_DATA)
        {
            if (!f4_stream_read(&hx_live.file, hx_live.blob_at + b.data_off, ptr, b.size))
            {
                snprintf(hx_live.last_err, sizeof(hx_live.last_err), "model file read error");
                return false;
            }
        }
        else
            memset(ptr, 0, b.size);
        ps5vk_flush_cpu_cache(ptr, b.size);
    }

    hx_live.n_images = v.hdr.n_images;
    for (uint32_t i = 0; i < v.hdr.n_images; i++)
    {
        const HxBinImage &im = v.images[i];
        hx_live.img_ids[i] = im.id;
        if (!f4_image(im.w, im.h, VkFormat(im.fmt), true, true, &hx_live.images[im.id], &hx_live.ia[im.id],
                      &hx_live.views[im.id], "HelixSR history"))
            return false;
        void *ptr = nullptr;
        if (vmaMapMemory(g_f4.va, hx_live.ia[im.id], &ptr) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req = {};
        vkGetImageMemoryRequirements(g_f4.dev, hx_live.images[im.id], &req);
        memset(ptr, 0, req.size);
        ps5vk_flush_cpu_cache(ptr, req.size);
        vmaUnmapMemory(g_f4.va, hx_live.ia[im.id]);
    }
#if G6_HX_FAST
    if (hx_live.fin.on && !hx_finish_mid(hx_live.fin, "HXF 1440p"))
        return false; /* no chain: GAME TAA shows */
#endif

#if G6_HX_DF
    /* the ring's UBOs (Model E's own) first, then the dark-spot fix's images (optional): the pass never takes their room */
    if (!hx_df_ubos_then_images(v))
        return false;
#else
    uint32_t bytes = HX_UBO_BYTES;
#if G6_HX_STABILITY
    if (hx_filter_ready && hx_filter_pair(v.hdr.lw, v.hdr.lh, v.hdr.ow, v.hdr.oh))
    {
        if (!f4_image(1280, 720, VK_FORMAT_R16G16B16A16_SFLOAT, true, true, &hx_live.filter_image,
                      &hx_live.filter_alloc, &hx_live.filter_view, "HX input"))
            return false;
        bytes += 256;
    }
#endif
    for (uint32_t i = 0; i < F4_RING; i++)
    {
        if (!f4_buffer(bytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, &g_f4.ubo[i], &g_f4.ubo_a[i], &g_f4.ubo_map[i],
                       "HelixSR constants"))
            return false;
#if G6_HX_STABILITY
        if (hx_live.filter_view && !hx_filter_descriptors(i)) return false;
#endif
        memset(g_f4.ubo_map[i], 0, bytes); /* the whole buffer, the stability filter's 256 bytes too */
        ps5vk_flush_cpu_cache(g_f4.ubo_map[i], bytes);
    }
#endif

#if G6_HX_FAST
    if (hx_live.fin.ls1 && !hx_finish_ls1_memory(hx_live.fin))
        hx_fast_ls1_drop("no memory for its images");
#endif

    /* The tables the chain runs from: hx_tables is the next load's once this one is READY */
    hx_live.n_dispatches = v.hdr.n_dispatches;
    memcpy(hx_live.dispatches, v.dispatches, (size_t)v.hdr.n_dispatches * sizeof(HxBinDispatch));
    memcpy(hx_live.plans, v.plans, (size_t)HX_MAX_PLANS * sizeof(HxBinPlan));
    for (uint32_t f = 0; f < HX_MAX_PLANS; f++)
        if (!f4_stream_read(&hx_live.file, hx_live.blob_at + v.plans[f].args_off, hx_live.templates[f], HX_UBO_BYTES))
        {
            snprintf(hx_live.last_err, sizeof(hx_live.last_err), "model file read error");
            return false;
        }
    if (!f4_stream_same(&hx_live.file)) /* the parts read above are the ones the checksum covered */
    {
        snprintf(hx_live.last_err, sizeof(hx_live.last_err), "model replaced while loading");
        return false;
    }

    hx_live.origin = __atomic_load_n(&g_f4_use, __ATOMIC_ACQUIRE);
#if G6_HX_DF
    hx_df_setup(v); /* the sets need the UBOs and the origin; without them the images go and Model E reads the game */
#endif
    return true;
}

static bool hx_byof_descriptors(uint32_t slot, uint32_t phase, VkDescriptorSet *sets)
{
    if (!hx_live.loaded)
        return false;
    const HxBundleView &v = hx_live.view;
    const HxBinPlan &p = hx_live.plans[phase];
    for (uint32_t j = 0; j < p.count; j++)
    {
        const HxBinDispatch &job = hx_live.dispatches[p.start + j];
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = g_f4.dpool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &g_f4.dsl[job.pipeline];
        if (vkAllocateDescriptorSets(g_f4.dev, &ai, sets + j) != VK_SUCCESS)
            return false;
        for (uint32_t h = 0; h < job.desc_count; h++)
        {
            const auto d = v.descriptor(job.desc_first + h);
            VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = sets[j];
            w.dstBinding = d.slot;
            w.dstArrayElement = d.element;
            w.descriptorType = VkDescriptorType(d.type);
            w.descriptorCount = 1;
            VkDescriptorBufferInfo bi = {};
            VkDescriptorImageInfo ii = {};
            if (d.type == 6u || d.type == 7u)
            {
                bi.buffer = d.resource == 1u ? g_f4.ubo[slot] : hx_live.buffers[d.resource];
                if (!bi.buffer)
                    return false;
                bi.offset = d.offset;
                bi.range = d.bytes;
                w.pBufferInfo = &bi;
            }
            else
            {
                ii.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
                if (d.type == 0u)
                    ii.sampler = d.resource ? g_f4.samp : hx_live.nearest;
                else
                {
                    ii.imageView = d.resource >= HX_MAX_RES_ID ? g_f4.dview[d.resource - HX_MAX_RES_ID]
                                                               : hx_live.views[d.resource];
#if G6_HX_STABILITY
                    if (hx_live.filter_view && d.type == 2u && d.resource == HX_MAX_RES_ID + 2u)
                        ii.imageView = hx_live.filter_view;
#endif
#if G6_HX_DF
                    if (hx_live.df_on && d.type == 2u && d.resource == HX_MAX_RES_ID + 2u)
                        ii.imageView = hx_live.df_view[0]; /* the game's colour, through the dark-spot fix */
#endif
#if G6_HX_FAST
                    if (hx_live.fin.on && d.resource == HX_MAX_RES_ID + 3u)
                        ii.imageView = hx_live.fin.mid_view; /* the network's output: the finish reads it */
#endif
                    if (!ii.imageView)
                        return false;
                }
                w.pImageInfo = &ii;
            }
            vkUpdateDescriptorSets(g_f4.dev, 1, &w, 0, nullptr);
        }
    }
    return true;
}

static void hx_byof_patch_ubo(uint8_t *u, uint32_t phase, float jx, float jy, float px, float py, bool reset)
{
    const HxBinPlan &plan = hx_live.plans[phase];
    memcpy(u, hx_live.templates[phase], HX_UBO_BYTES);
    if (plan.x)
        memcpy(u + plan.x, &jx, 4);
    if (plan.y)
        memcpy(u + plan.y, &jy, 4);
    if (plan.x2)
        memcpy(u + plan.x2, &jx, 4);
    if (plan.y2)
        memcpy(u + plan.y2, &jy, 4);
    if (plan.prevX && plan.prevY)
    {
        memcpy(u + plan.prevX, &px, 4);
        memcpy(u + plan.prevY, &py, 4);
    }
    if (plan.reset)
    {
        const uint32_t rval = reset ? 1u : 0u;
        memcpy(u + plan.reset, &rval, 4);
    }
    ps5vk_flush_cpu_cache(u, HX_UBO_BYTES);
}

static int hx_byof_record_slot(VkCommandBuffer cmd, uint64_t seq, f4_slot &s)
{
    const uint32_t i = (uint32_t)(seq % F4_RING);
    const uint64_t n = seq - hx_live.origin;
    s.hx_phase = n == 0 ? 0u : (n & 1u) ? 1u : 2u;
    const HxBinPlan &p = hx_live.plans[s.hx_phase];
    const VkDescriptorSet *sets = n ? hx_live.sets[i] : hx_live.initial;
    int extra = 0; /* the passes before HelixSR's: ps5vk puts a barrier after each, f4_build_slot counts them */
#if G6_HX_DF
    extra += hx_df_record(cmd, i, s);
#endif
#if G6_HX_STABILITY
    s.hx_filter = hx_live.filter_view != VK_NULL_HANDLE;
    if (s.hx_filter)
    {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[F4_PIPE_EXP]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[F4_PIPE_EXP], 0, 1,
                                &hx_live.filter_sets[i], 0, nullptr);
        vkCmdDispatch(cmd, 160, 90, 1);
    }
#endif
    for (uint32_t j = 0; j < p.count; j++)
    {
        const HxBinDispatch &job = hx_live.dispatches[p.start + j];
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pipe[job.pipeline]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, g_f4.pl[job.pipeline], 0, 1, &sets[j], 0,
                                nullptr);
        vkCmdDispatch(cmd, job.x, job.y, job.z);
    }
#if G6_HX_STABILITY
    if (s.hx_filter) extra++;
#endif
#if G6_HX_FAST
    if (hx_live.fin.on) /* the pick is read once a block */
        extra += hx_finish_record(cmd, hx_live.fin, __atomic_load_n(&hx_fast_finish, __ATOMIC_ACQUIRE));
#endif
    return (int)p.count + extra;
}
