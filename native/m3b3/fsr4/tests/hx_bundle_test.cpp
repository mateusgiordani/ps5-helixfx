// SPDX-License-Identifier: GPL-3.0-only
// Host unit tests for HXPS5B01 BYOF bundle validation.
#include "../hx_bundle.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static int g_fail = 0;
#define CHECK(cond, msg)                                                                                       \
    do                                                                                                         \
    {                                                                                                          \
        if (!(cond))                                                                                           \
        {                                                                                                      \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, msg);                                              \
            g_fail++;                                                                                          \
        }                                                                                                      \
    } while (0)

static std::vector<uint8_t> make_valid_bundle()
{
    std::vector<uint8_t> blob(3u * HX_UBO_BYTES + 64u, 0);
    const uint32_t spv[5] = {HX_SPV_MAGIC, 0x00010500u, 0, 1, 0};
    memcpy(blob.data(), spv, sizeof(spv));
    const uint32_t wdata[4] = {1, 2, 3, 4};
    memcpy(blob.data() + 32, wdata, sizeof(wdata));

    HxBinBuffer buf = {2, 16, 0x20, 32};
    HxBinImage img = {10, 2560, 1440, 97};
    HxBinLayout lay[3] = {{0, 6, 1}, {32, 7, 1}, {96, 0, 1}};
    HxBinPipe pipe = {0, 5, 0, 3};
    HxBinDescriptor desc[3] = {
        {0, 0, 6, 1, 0, 0, 64},
        {32, 0, 7, 2, 0, 0, 16},
        {96, 0, 0, 1, 0, 0, 0},
    };
    HxBinDispatch disp[3] = {
        {0, 16, 16, 1, 0, 3},
        {0, 16, 16, 1, 0, 3},
        {0, 16, 16, 1, 0, 3},
    };
    HxBinPlan plans[3] = {
        {0, 1, 64, 16, 20, 0, 0, 24, 28, 0},
        {1, 1, 64 + HX_UBO_BYTES, 16, 20, 32, 36, 24, 28, 40},
        {2, 1, 64 + 2 * HX_UBO_BYTES, 16, 20, 32, 36, 24, 28, 40},
    };

    HxBundleHeader h{};
    memcpy(h.magic, HX_BUNDLE_MAGIC, 8);
    h.version = HX_BUNDLE_VERSION;
    h.flags = HX_BUNDLE_FLAG_WAVE64 | HX_BUNDLE_FLAG_MVLO;
    h.lw = 1920;
    h.lh = 1080;
    h.ow = 2560;
    h.oh = 1440;
    h.vram_bytes = 16 + 2560 * 1440 * 8 + 8 * HX_UBO_BYTES + (16 << 20);
    h.ubo_bytes = HX_UBO_BYTES;
    h.n_buffers = 1;
    h.n_images = 1;
    h.n_layouts = 3;
    h.n_pipes = 1;
    h.n_descriptors = 3;
    h.n_dispatches = 3;
    h.n_plans = 3;
    h.blob_bytes = (uint32_t)blob.size();

    std::vector<uint8_t> out;
    auto push = [&](const void *p, size_t n) {
        const auto *b = static_cast<const uint8_t *>(p);
        out.insert(out.end(), b, b + n);
    };
    push(&h, sizeof(h));
    push(&buf, sizeof(buf));
    push(&img, sizeof(img));
    push(lay, sizeof(lay));
    push(&pipe, sizeof(pipe));
    push(desc, sizeof(desc));
    push(disp, sizeof(disp));
    push(plans, sizeof(plans));
    push(blob.data(), blob.size());

    const uint64_t fnv = hx_bundle_fnv64(out.data() + sizeof(HxBundleHeader), out.size() - sizeof(HxBundleHeader));
    memcpy(out.data() + offsetof(HxBundleHeader, payload_fnv64), &fnv, sizeof(fnv));
    return out;
}

static void rehash(std::vector<uint8_t> &raw)
{
    const uint64_t fnv = hx_bundle_fnv64(raw.data() + sizeof(HxBundleHeader), raw.size() - sizeof(HxBundleHeader));
    memcpy(raw.data() + offsetof(HxBundleHeader, payload_fnv64), &fnv, sizeof(fnv));
}

int main(int argc, char **argv)
{
    char path[128];
    hx_bundle_path(path, sizeof(path), "/data/helixsr", 1920, 1080, 2560, 1440);
    CHECK(strcmp(path, "/data/helixsr/model-e-1920x1080-2560x1440.hxbin") == 0, "bundle path");

    auto raw = make_valid_bundle();
    HxBundleView v{};
    char err[128]{};
    CHECK(hx_bundle_parse(raw.data(), raw.size(), &v, err, sizeof(err)), "valid bundle must pass");
    // the reservation's margin is its own: the file's spare is not reserved as well
    CHECK(hx_bundle_need(v.hdr.vram_bytes) == 16ull + 2560ull * 1440 * 8 + 8ull * HX_UBO_BYTES, "spare counted twice");
    CHECK(hx_bundle_need(0) == 0 && hx_bundle_need(HX_EST_SPARE) == HX_EST_SPARE, "need of an empty file");
    CHECK(v.hdr.lw == 1920 && v.hdr.oh == 1440 && v.hdr.n_pipes == 1, "header fields");

    // Bad checksum
    auto bad_crc = raw;
    bad_crc.back() ^= 0xff;
    CHECK(!hx_bundle_parse(bad_crc.data(), bad_crc.size(), &v, err, sizeof(err)), "corrupted byte rejected");

    // Truncated
    CHECK(!hx_bundle_parse(raw.data(), raw.size() - 4, &v, err, sizeof(err)), "truncated rejected");

    // Bad magic
    auto bad_magic = raw;
    bad_magic[0] = 'X';
    CHECK(!hx_bundle_parse(bad_magic.data(), bad_magic.size(), &v, err, sizeof(err)), "bad magic rejected");

    // Missing wave64 flag
    for (size_t field : {offsetof(HxBundleHeader, flags), offsetof(HxBundleHeader, reserved),
                         offsetof(HxBundleHeader, vram_bytes)})
    {
        auto bad = raw;
        bad[field] ^= 2;
        CHECK(!hx_bundle_parse(bad.data(), bad.size(), &v, err, sizeof(err)), "invalid header accepted");
    }
    auto bad_wave = raw;
    uint32_t flags = HX_BUNDLE_FLAG_MVLO;
    memcpy(bad_wave.data() + offsetof(HxBundleHeader, flags), &flags, 4);
    rehash(bad_wave);
    CHECK(!hx_bundle_parse(bad_wave.data(), bad_wave.size(), &v, err, sizeof(err)), "non-wave64 rejected");

    // Bad SPIR-V magic
    auto bad_spv = raw;
    const size_t blob_off = raw.size() - v.hdr.blob_bytes;
    bad_spv[blob_off] ^= 1;
    rehash(bad_spv);
    CHECK(!hx_bundle_parse(bad_spv.data(), bad_spv.size(), &v, err, sizeof(err)), "bad SPIR-V rejected");

    // Out-of-bounds UBO patch offset
    auto bad_patch = raw;
    const size_t plans_off = blob_off - 3 * sizeof(HxBinPlan);
    uint32_t bad_off = HX_UBO_BYTES;
    memcpy(bad_patch.data() + plans_off + offsetof(HxBinPlan, x), &bad_off, 4);
    rehash(bad_patch);
    CHECK(!hx_bundle_parse(bad_patch.data(), bad_patch.size(), &v, err, sizeof(err)), "bad UBO offset rejected");

    for (unsigned field = 0; field < 7; ++field)
        for (uint32_t value : {0u, 3u, HX_UBO_BYTES - 4, HX_UBO_BYTES, UINT32_MAX - 3})
        {
            auto copy = raw;
            memcpy(copy.data() + plans_off + sizeof(HxBinPlan) + offsetof(HxBinPlan, x) + field * 4, &value, 4);
            rehash(copy);
            CHECK(hx_bundle_parse(copy.data(), copy.size(), &v) == (value == HX_UBO_BYTES - 4), "patch boundary");
        }
    CHECK(hx_bundle_parse(raw.data(), raw.size(), &v), "odd layout");
    CHECK(uintptr_t(v.descriptors) % 8 == 4, "unaligned wire descriptor");
    const size_t layout_off = reinterpret_cast<const uint8_t *>(v.layouts) - raw.data();
    const size_t start = v.descriptors - raw.data();
    for (auto layout : {HxBinLayout{0, 7, 1}, HxBinLayout{32, 7, 0}, HxBinLayout{32, 7, 33},
                        HxBinLayout{32, 5, 1}, HxBinLayout{128, 7, 1}})
    {
        auto copy = raw;
        memcpy(copy.data() + layout_off + sizeof(layout), &layout, sizeof(layout));
        rehash(copy);
        CHECK(!hx_bundle_parse(copy.data(), copy.size(), &v), "invalid layout");
    }
    CHECK(hx_bundle_parse(raw.data(), raw.size(), &v), "descriptor fixture");
    for (auto d : {v.descriptor(0), HxBinDescriptor{32,1,7,2,0,0,4}, HxBinDescriptor{32,0,6,2,0,0,4},
                   HxBinDescriptor{128,0,7,2,0,0,4}, HxBinDescriptor{32,0,7,2,1,0,16},
                   HxBinDescriptor{32,0,7,2,1,0,UINT64_MAX-1}, HxBinDescriptor{32,0,7,2,0,0,0}})
    {
        auto copy = raw;
        memcpy(copy.data() + start + sizeof(d), &d, sizeof(d));
        rehash(copy);
        CHECK(!hx_bundle_parse(copy.data(), copy.size(), &v), "invalid descriptor");
    }
    for (uint64_t bytes : {UINT64_MAX, UINT64_MAX - 1, uint64_t(HX_UBO_BYTES)})
    {
        auto copy = raw;
        HxBinDescriptor ubo{0, 0, 6, 1, 4, 0, bytes};
        memcpy(copy.data() + start, &ubo, sizeof(ubo));
        rehash(copy);
        CHECK(!hx_bundle_parse(copy.data(), copy.size(), &v), "UBO range wrap");
    }
    CHECK(hx_bundle_parse(raw.data(), raw.size(), &v), "pool fixture");
    HxBinDispatch jobs[32]{};
    HxBinPlan plans[3]{};
    v.dispatches = jobs;
    v.plans = plans;
    for (auto &p : plans) p.count = 28;
    CHECK(hx_bundle_fits_pool(v, 8, false) && !hx_bundle_fits_pool(v, 8, true), "filter pool limit");
    HxBinLayout layouts[] = {{0,6,32}, {32,7,1}, {96,0,1}};
    v.layouts = layouts;
    CHECK(!hx_bundle_fits_pool(v, 8, false), "per-type pool limit");
    layouts[0].count = 1;
    plans[1].count = 32;
    CHECK(!hx_bundle_fits_pool(v, 8, false), "phase pool limit");
    for (int i = 1; i < argc; ++i)
    {
        FILE *f = fopen(argv[i], "rb");
        if (!f || fseek(f, 0, SEEK_END)) return 2;
        std::vector<uint8_t> file(ftell(f));
        rewind(f);
        if (fread(file.data(), 1, file.size(), f) != file.size()) return 2;
        fclose(f);
        CHECK(hx_bundle_parse(file.data(), file.size(), &v, err, sizeof(err)) &&
              hx_bundle_fits_pool(v, 8, true), err);
    }
    printf("Model E packages tested: %d\n", argc - 1);
    if (g_fail)
        return 1;
    printf("hx_bundle_test: all checks passed\n");
    return 0;
}
