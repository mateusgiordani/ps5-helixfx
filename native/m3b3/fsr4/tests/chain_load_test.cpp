// SPDX-License-Identifier: GPL-3.0-only
// Host test of a HelixSR bundle's load in parts: helixsr_byof.inc's own hx_byof_load_file / hx_byof_spirv (cut out by
// run_chain_load_test.sh), f4_stream.h, f4_load.h - against the whole-file parse of hx_bundle.h.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <utime.h>
#include <atomic>
#include <thread>
#include "../hx_bundle.h"
#include "../f4_stream.h"
#include "../f4_load.h"
static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s (%s)\n", __LINE__, #c, hx_live.last_err); } } while (0)
#define HX_BYOF_DIR g_dir
static const char *g_dir = ".";
#define F4L(...) (void)snprintf(g_log, sizeof(g_log), __VA_ARGS__)
static char g_log[512];
static struct { f4_stream file; uint64_t blob_at; HxBundleView view; bool loaded; char last_err[128]; } hx_live;
alignas(16) static uint8_t hx_tables[HX_MAX_TABLE_BYTES];
static void hx_byof_free_file(void)
{
    f4_stream_close(&hx_live.file);
    hx_live.loaded = false;
    memset(&hx_live.view, 0, sizeof(hx_live.view));
}
#define F4_RING 8u // fsr4_f4.inc, used by the loader pool check
#include "loader.inc"

static std::vector<uint8_t> slurp(const std::string &p)
{
    std::vector<uint8_t> v;
    if (FILE *f = fopen(p.c_str(), "rb")) { fseek(f, 0, SEEK_END); v.resize((size_t)ftell(f)); rewind(f); if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear(); fclose(f); }
    return v;
}
static void put(const std::string &p, const std::vector<uint8_t> &v) { FILE *f = fopen(p.c_str(), "wb"); if (!v.empty()) fwrite(v.data(), 1, v.size(), f); fclose(f); }
static std::vector<uint8_t> synthetic(void)
{
    // three shaders over the chunk size and one under it, one weight buffer across chunks
    const uint32_t words[4] = {5, 20000, 98366, 33};
    std::vector<uint8_t> blob;
    HxBinPipe pipes[4];
    for (int i = 0; i < 4; i++)
    {
        pipes[i] = {(uint32_t)blob.size(), words[i], 0, 1};
        for (uint32_t w = 0; w < words[i]; w++) { const uint32_t x = w ? w * 2654435761u + i : HX_SPV_MAGIC; blob.insert(blob.end(), (const uint8_t *)&x, (const uint8_t *)&x + 4); }
    }
    const uint32_t wat = (uint32_t)blob.size(), wn = 300000;
    for (uint32_t i = 0; i < wn; i++) blob.push_back((uint8_t)(i * 7 + (i >> 9)));
    const uint32_t uat = (uint32_t)blob.size();
    blob.resize(blob.size() + 3 * HX_UBO_BYTES, 3);
    HxBinBuffer b = {2, wn, 0x20, wat};
    HxBinImage im = {10, 2560, 1440, 97};
    HxBinLayout l = {32, 7, 1};
    HxBinDescriptor d = {32, 0, 7, 2, 0, 0, 16};
    HxBinDispatch q[3] = {{0, 1, 1, 1, 0, 1}, {1, 1, 1, 1, 0, 1}, {2, 1, 1, 1, 0, 1}};
    HxBinPlan p[3] = {{0, 1, uat, 16, 20, 0, 0, 24, 28, 0}, {1, 1, uat + HX_UBO_BYTES, 16, 20, 32, 36, 24, 28, 40}, {2, 1, uat + 2 * HX_UBO_BYTES, 16, 20, 32, 36, 24, 28, 40}};
    HxBundleHeader h{};
    memcpy(h.magic, HX_BUNDLE_MAGIC, 8);
    h.version = HX_BUNDLE_VERSION, h.flags = HX_BUNDLE_FLAG_WAVE64 | HX_BUNDLE_FLAG_MVLO;
    h.lw = 1920, h.lh = 1080, h.ow = 2560, h.oh = 1440, h.ubo_bytes = HX_UBO_BYTES;
    h.vram_bytes = wn + 2560 * 1440 * 8 + 8 * HX_UBO_BYTES + (16 << 20);
    h.n_buffers = h.n_images = h.n_layouts = h.n_descriptors = 1, h.n_pipes = 4, h.n_dispatches = h.n_plans = 3;
    h.blob_bytes = (uint32_t)blob.size();
    std::vector<uint8_t> o;
    const auto add = [&](const void *x, size_t n) { o.insert(o.end(), (const uint8_t *)x, (const uint8_t *)x + n); };
    add(&h, sizeof(h)), add(&b, sizeof(b)), add(&im, sizeof(im)), add(&l, sizeof(l)), add(pipes, sizeof(pipes)), add(&d, sizeof(d)), add(q, sizeof(q)), add(p, sizeof(p)), add(blob.data(), blob.size());
    const uint64_t s = hx_bundle_fnv64(o.data() + sizeof(h), o.size() - sizeof(h));
    memcpy(o.data() + offsetof(HxBundleHeader, payload_fnv64), &s, 8);
    return o;
}
static int open_fds(void) { int n = 0; for (int i = 0; i < 256; i++) n += fcntl(i, F_GETFD) >= 0; return n; }

static void same_as_whole(const std::string &path)
{
    const auto raw = slurp(path);
    HxBundleView w{};
    char err[96];
    CHECK(hx_bundle_parse(raw.data(), raw.size(), &w, err, sizeof(err)));
    f4_stream_peak = 0;
    CHECK(hx_byof_load_file(w.hdr.lw, w.hdr.lh, w.hdr.ow, w.hdr.oh, w.hdr.vram_bytes));
    if (!hx_live.loaded) return;
    CHECK(memcmp(hx_tables, raw.data(), raw.size() - w.hdr.blob_bytes) == 0);
    size_t largest = 0;
    for (uint32_t k = 0; k < w.hdr.n_pipes; k++)
    {
        const size_t n = (size_t)w.pipes[k].spv_words * 4;
        largest = n > largest ? n : largest;
        const uint32_t *s = hx_byof_spirv(k);
        CHECK(s && memcmp(s, w.blob + w.pipes[k].spv_off, n) == 0);
    }
    CHECK(hx_byof_spirv(w.hdr.n_pipes) == nullptr);
    for (uint32_t i = 0; i < w.hdr.n_buffers; i++)
        if (w.buffers[i].data_off != HX_NO_DATA)
        {
            std::vector<uint8_t> d(w.buffers[i].size + 1, 0xee);
            CHECK(f4_stream_read(&hx_live.file, hx_live.blob_at + w.buffers[i].data_off, d.data(), w.buffers[i].size));
            CHECK(memcmp(d.data(), w.blob + w.buffers[i].data_off, w.buffers[i].size) == 0 && d.back() == 0xee);
        }
    CHECK(f4_stream_same(&hx_live.file) && f4_stream_peak == largest);
    printf("  %s: %zu KiB file, %zu KiB the largest part in memory\n", path.c_str() + path.rfind('/') + 1, raw.size() >> 10, f4_stream_peak >> 10);
    hx_byof_free_file();
}

int main(int argc, char **argv)
{
    const std::string f = "./model-e-1920x1080-2560x1440.hxbin";
    const auto good = synthetic();
    HxBundleHeader h; memcpy(&h, good.data(), sizeof(h));
    const auto load = [&] { return hx_byof_load_file(1920, 1080, 2560, 1440, h.vram_bytes); };
    const auto refused = [&](const char *why) { const bool r = !load() && !hx_live.loaded && !hx_live.file.fd1 && strstr(hx_live.last_err, why); return r; };
    const int fds = open_fds();
    CHECK(refused("missing"));
    put(f, good); same_as_whole(f);
    for (int i = 0; i < 50; i++) { CHECK(load() && hx_byof_spirv(2)); if (i & 1) hx_byof_free_file(); } // repeated, closed or not
    hx_byof_free_file();
    CHECK(open_fds() == fds);
    auto bad = good; bad[bad.size() / 2] ^= 1; put(f, bad); CHECK(refused("damaged"));
    bad = good; bad.resize(bad.size() - 4); put(f, bad); CHECK(refused("incomplete"));
    bad = good; bad.push_back(0); put(f, bad); CHECK(refused("incomplete"));
    bad.resize(40); put(f, bad); CHECK(refused("too short"));
    put(f, {}); CHECK(refused("missing"));
    bad = good; bad[0] = 'X'; put(f, bad); CHECK(refused("magic"));
    put("./model-e-1280x720-2560x1440.hxbin", good);
    CHECK(!hx_byof_load_file(1280, 720, 2560, 1440, h.vram_bytes) && strstr(hx_live.last_err, "another size"));
    put(f, good);
    CHECK(!hx_byof_load_file(1920, 1080, 2560, 1440, h.vram_bytes + 1) && strstr(hx_live.last_err, "restart"));
    // a shader whose first word is not SPIR-V, under a right checksum
    bad = good; bad[good.size() - h.blob_bytes] ^= 1;
    const uint64_t s = hx_bundle_fnv64(bad.data() + sizeof(h), bad.size() - sizeof(h));
    memcpy(bad.data() + offsetof(HxBundleHeader, payload_fnv64), &s, 8);
    put(f, bad); CHECK(load() && !hx_byof_spirv(0) && hx_byof_spirv(1));
    // changed while a chain is built: written in place (cut, or another time), and replaced by a rename (the open one goes on)
    put(f, good); CHECK(load() && f4_stream_same(&hx_live.file));
    CHECK(truncate(f.c_str(), 1000) == 0 && !hx_byof_spirv(2) && !f4_stream_same(&hx_live.file));
    put(f, good); CHECK(load());
    const timespec times[2] = {{1000, 100}, {1000, 100}};
    CHECK(utimensat(AT_FDCWD, f.c_str(), times, 0) == 0 && load());
    auto rewrite = good;
    rewrite[good.size() - h.blob_bytes + hx_live.view.pipes[0].spv_off + 4] ^= 1;
    put(f, rewrite);
    CHECK(utimensat(AT_FDCWD, f.c_str(), times, 0) == 0);
    CHECK(f4_stream_same(&hx_live.file) && !hx_byof_spirv(0));
    const timespec changed[2] = {{1000, 200}, {1000, 200}};
    CHECK(utimensat(AT_FDCWD, f.c_str(), changed, 0) == 0 && !f4_stream_same(&hx_live.file));
    put(f, good); CHECK(load());
    utimbuf t = {1000, 1000}; utime(f.c_str(), &t); CHECK(!f4_stream_same(&hx_live.file));
    CHECK(load()); put("./new", bad); CHECK(rename("./new", f.c_str()) == 0 && f4_stream_same(&hx_live.file) && hx_byof_spirv(0));
    hx_byof_free_file();
    CHECK(open_fds() == fds);

    // Short read followed by EOF must never report a full page.
    int ends[2];
    CHECK(pipe(ends) == 0);
    CHECK(write(ends[1], "abc", 3) == 3);
    close(ends[1]);
    char short_page[8] = {};
    CHECK(!f4_read_exact(ends[0], short_page, sizeof(short_page)) && !memcmp(short_page, "abc", 3));
    close(ends[0]);

    // the menu's words
    char l1[96]; const char *l2 = nullptr;
    CHECK(!f4_load_text(3, l1, sizeof(l1), &l2));
    f4_load_begin(3, 1);
    CHECK(f4_load_text(3, l1, sizeof(l1), &l2) && !strcmp(l1, "Loading the model: 0%.") && !f4_load_text(2, l1, sizeof(l1), &l2));
    uint32_t key = f4_load_key(); int redraws = 0;
    for (int i = 0; i <= 26; i++) { f4_load_at(i, 26); if (f4_load_key() != key) key = f4_load_key(), redraws++; }
    CHECK(f4_load_text(3, l1, sizeof(l1), &l2) && strstr(l1, "99%") && redraws <= 10);
    f4_load_failed("not enough memory");
    CHECK(f4_load_key() != key && f4_load_text(3, l1, sizeof(l1), &l2) && strstr(l1, "Not loaded: not enough memory."));
    f4_load_begin(3, 2); f4_load_failed("second");
    CHECK(f4_load_text(3, l1, sizeof(l1), &l2) && strstr(l1, "second"));

    // The renderer can hold a failure text while the worker reuses both slots.
    std::atomic<bool> done{false};
    std::atomic<unsigned> reads{0};
    std::thread writer([&] {
        for (unsigned i = 0; i < 20000; ++i)
        {
            f4_load_begin(i & 1, i);
            f4_load_failed(i & 1 ? "BBBBBBBBBBBBBBBBBBBB" : "AAAAAAAAAAAAAAAAAAAA");
            if (!(i % 32)) std::this_thread::yield();
        }
        done = true;
    });
    while (!done)
        if (f4_load_text(0, l1, sizeof(l1), &l2) && !strncmp(l1, "Not loaded:", 11))
        {
            ++reads;
            if (!strstr(l1, "AAAAAAAAAAAAAAAAAAAA")) ++fails;
        }
    writer.join();
    printf("  concurrent failure text snapshots: %u\n", reads.load());

    for (int i = 1; i < argc; i++) { const std::string p = argv[i]; static std::string d; d = p.substr(0, p.rfind('/')); g_dir = d.c_str(); same_as_whole(p); }
    printf("chain_load_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
