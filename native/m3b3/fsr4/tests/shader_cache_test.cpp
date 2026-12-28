// SPDX-License-Identifier: GPL-3.0-only
// Host test of fsr4/shader_cache.h with the driver's own ps5vk_shader_cache.o (the PS5 object, linked on Linux).
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/resource.h>
#include <utime.h>
#define F4SC_ROOT "cache"
#define F4SC_OFF_FLAG "off.flag"
#define F4SC_TAG "0123456789abcdef"
#define F4SC_MAX_BYTES (1u << 20)
#define F4SC_BENCH "bench"
#define F4SC_BENCH_FLAG "bench."
#include "../shader_cache.h"

// what the FreeBSD object expects of its libc
extern "C" {
int __isthreaded = 1;
FILE *__stderrp;
int *__error(void) { return &errno; }
void ps5fg_test_unused(void) {}
FILE *ps5fg_log_fopen(const char *p, const char *how) { return fopen(p, how); }
bool ps5vk_shader_cache_key(const uint32_t *words, size_t size, const void *options, void *key);
}
struct Output // psbc_compile.h's PsbcShaderOutput, by its layout in the object
{
    void *data; size_t size; void *code; size_t code_size;
    uint32_t version; uint8_t meta[0xd28 - 0x24];
};
static_assert(sizeof(Output) == 0xd28, "layout");
extern "C" void psbc_free_output(Output *o) { free(o->data); free(o->code); memset(o, 0, sizeof(*o)); }

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static uint64_t ticks = 0;
static uint64_t fake_clock(void) { return ticks += 10; }

static int compiles = 0;
alignas(16) static char key_path[4096];
// the driver's order (ps5vk_pipeline.c): key, load, else compile and store
static std::string pipeline(const std::vector<uint32_t> &spv, bool scoped = false)
{
    alignas(16) static uint8_t options[65536];
    alignas(16) static char key[4096];
    memset(key, 0, sizeof(key));
    Output out = {};
    if (!scoped) f4sc_scope = 1;
    const bool keyed = ps5vk_shader_cache_key(spv.data(), spv.size() * 4, options, key);
    memcpy(key_path, key, sizeof(key_path));
    if (!keyed || !ps5fg_shader_cache_load(key, &out))
    {
        compiles++;
        out.size = 64, out.data = malloc(64), memset(out.data, 7, 64);
        out.code_size = spv.size() * 8, out.code = malloc(out.code_size);
        for (size_t i = 0; i < out.code_size; i++)
            ((uint8_t *)out.code)[i] = (uint8_t)(spv[i / 8] * 31u + i);
        out.version = 0xe;
        if (keyed)
            ps5fg_shader_cache_store(key, &out);
    }
    if (!scoped) f4sc_scope = 0;
    const std::string isa((const char *)out.code, out.code_size);
    psbc_free_output(&out);
    return isa;
}
static void session(void) { f4sc_marked = false, f4sc_dir[0] = 0, f4sc_n = {}, compiles = 0; }
static bool there(const std::string &p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static void put(const std::string &p, size_t n) { FILE *f = fopen(p.c_str(), "wb"); std::string s(n, 'x'); fwrite(s.data(), 1, n, f); fclose(f); }
static int entries(const std::string &d) { int n = 0; if (DIR *h = opendir(d.c_str())) { while (dirent *e = readdir(h)) n += e->d_name[0] != '.'; closedir(h); } return n; }

int main()
{
    __stderrp = stderr;
    f4sc_clock = fake_clock;
    char what[256];
    const std::string dir = "cache/0123456789abcdef";
    std::vector<std::vector<uint32_t>> k;
    for (uint32_t i = 0; i < 16; i++)
        k.push_back(std::vector<uint32_t>(1000 + i, 0x07230203u + i));

    // cold, then the same session, then a new one
    CHECK(f4sc_start(what, sizeof(what)));
    std::vector<std::string> isa;
    for (auto &s : k) isa.push_back(pipeline(s));
    CHECK(compiles == 16 && f4sc_n.misses == 16 && f4sc_n.stored == 16 && f4sc_n.store_failed == 0 && f4sc_n.bad == 0);
    for (size_t i = 0; i < k.size(); i++) CHECK(pipeline(k[i]) == isa[i]);
    CHECK(compiles == 16 && f4sc_n.hits == 16 && f4sc_n.load_ns > 0 && f4sc_n.store_ns > 0);
    session();
    CHECK(f4sc_start(what, sizeof(what)));
    for (size_t i = 0; i < k.size(); i++) CHECK(pipeline(k[i]) == isa[i]);
    CHECK(compiles == 0 && f4sc_n.hits == 16);
    // another shader is never given this one's code
    auto other = k[0]; other[500] ^= 1;
    CHECK(pipeline(other) != isa[0] && compiles == 1);

    // damaged and cut entries: compiled again, replaced, then hit
    for (int cut = 0; cut < 2; cut++)
    {
        pipeline(k[3]);
        const std::string p = key_path;
        if (cut) CHECK(truncate(p.c_str(), 4000) == 0);
        else { FILE *f = fopen(p.c_str(), "r+b"); fseek(f, -5, SEEK_END); fputc(0x5a, f); fputc(0xa5, f); fclose(f); }
        const f4sc_counts a = f4sc_n;
        CHECK(pipeline(k[3]) == isa[3]);
        CHECK(f4sc_n.bad == a.bad + 1 && f4sc_n.stored == a.stored + 1);
        CHECK(pipeline(k[3]) == isa[3] && f4sc_n.hits == a.hits + 1);
    }

    // outside the scope the driver is not given our directory
    f4sc_scope = 0;
    CHECK(ps5fg_cache_getenv("PS5VK_SHADER_CACHE_DIR") == nullptr);
    f4sc_scope = 1;
    char *foreign = f4sc_dir;
    std::thread concurrent([&] { foreign = ps5fg_cache_getenv("PS5VK_SHADER_CACHE_DIR"); });
    concurrent.join();
    CHECK(!foreign);
    CHECK(ps5fg_cache_getenv("PS5VK_SHADER_CACHE_DIR") == f4sc_dir && ps5fg_cache_getenv("HOME") == nullptr);
    f4sc_scope = 0;

    const auto hits = f4sc_n.hits;
    Output external = {};
    CHECK(ps5fg_shader_cache_load(key_path, &external) && f4sc_n.hits == hits);
    psbc_free_output(&external);

    // F4t can be the first user, nest inside an unproven neural load, or
    // interrupt a bench. Its misses must not detach the driver's callback.
    {
        static int misses;
        f4sc_missed = [] { ++misses; };
        auto shader = k[0];
        shader[8] ^= 33;
        const auto a = f4sc_n;
        {
            f4sc_lsfg_scope guard;
            CHECK(f4sc_scope && there("cache/loading") && dir == f4sc_dir);
            auto cold = pipeline(shader, true);
            CHECK(pipeline(shader, true) == cold);
            CHECK(misses == 1 && f4sc_n.hits == a.hits + 1 && f4sc_n.misses == a.misses + 1);
            CHECK(f4sc_n.load_ns > a.load_ns && f4sc_n.stored == a.stored + 1);
        }
        // Model an entire warm AttachDietChain using distinct synthetic keys.
        const auto batch = [&] {
            f4sc_lsfg_scope guard;
            for (unsigned i = 0; i < 76; ++i) {
                shader[7] = i;
                (void)pipeline(shader, true);
            }
        };
        batch();
        const auto cold = f4sc_n;
        const auto begin = std::chrono::steady_clock::now();
        batch();
        const auto elapsed = std::chrono::steady_clock::now() - begin;
        CHECK(cold.misses == a.misses + 77 && misses == 77);
        CHECK(f4sc_n.hits == cold.hits + 76 && f4sc_n.misses == cold.misses);
        printf("F4t synthetic warm batch: 76 entries, %.3f ms (host cache only)\n",
               std::chrono::duration<double, std::milli>(elapsed).count());
        CHECK(!f4sc_scope && !there("cache/loading") && f4sc_missed);
        f4sc_mark(true);
        { f4sc_lsfg_scope guard; CHECK(there("cache/loading")); }
        CHECK(f4sc_marked && there("cache/loading"));
        f4sc_mark(false);
        put("bench.warm", 1);
        (void)f4sc_select();
        f4sc_mark(true);
        { f4sc_lsfg_scope guard; CHECK(dir == f4sc_dir && there("cache/loading") && there("bench/loading")); }
        CHECK(!there("cache/loading") && there("bench/loading") && f4sc_marked);
        unlink("bench.warm");
        (void)f4sc_select();
        CHECK(rmdir("bench/0123456789abcdef") == 0 && rmdir("bench") == 0);
        put("off.flag", 1);
        { f4sc_lsfg_scope guard; CHECK(!f4sc_scope && !there("cache/loading")); }
        unlink("off.flag");
        f4sc_missed = nullptr;
    }
    // the marker: a clean session removes it, a session that ended in the window empties the cache
    f4sc_mark(true);  CHECK(there("cache/loading"));
    f4sc_mark(false); CHECK(!there("cache/loading"));
    f4sc_mark(true);
    session();
    CHECK(f4sc_start(what, sizeof(what)) && strstr(what, "EMPTIED") && entries(dir) == 0 && !there("cache/loading"));
    CHECK(pipeline(k[1]) == isa[1] && compiles == 1);

    // another build's directory goes, a name that is not a tag and foreign files stay; temporaries go
    mkdir("cache/fedcba9876543210", 0777); put("cache/fedcba9876543210/a.bin", 10);
    mkdir("cache/my-private-files", 0777); put("cache/my-private-files/own.bin", 10);
    mkdir("elsewhere", 0777); put("elsewhere/own.bin", 10);
    CHECK(symlink("../elsewhere", "cache/bbbbbbbbbbbbbbbb") == 0);
    mkdir("cache/mine", 0777); put("cache/mine/a.bin", 10);
    mkdir("cache/aaaaaaaaaaaaaaaa", 0777); put("cache/aaaaaaaaaaaaaaaa/notes.txt", 10);
    put(dir + "/x.bin.12.tmp", 100); put(dir + "/readme.txt", 100);
    session();
    CHECK(f4sc_start(what, sizeof(what)));
    CHECK(there("cache/my-private-files/own.bin") && there("elsewhere/own.bin"));
    CHECK(!there("cache/fedcba9876543210") && there("cache/mine/a.bin") && there("cache/aaaaaaaaaaaaaaaa/notes.txt"));
    CHECK(!there(dir + "/x.bin.12.tmp") && there(dir + "/readme.txt"));
    CHECK(pipeline(k[1]) == isa[1] && compiles == 0);

    // the measurements' cache: off, cold and warm, the player's own entries untouched throughout
    {
        session();
        CHECK(f4sc_start(what, sizeof(what)) && !strcmp(f4sc_select(), "player's"));
        for (auto &x : k) pipeline(x);
        const int own = entries(dir), c0 = compiles;
        static int missed; missed = 0;
        f4sc_missed = [] { missed++; };
        const auto all = [&] { const int at = compiles; for (size_t i = 0; i < k.size(); i++) CHECK(pipeline(k[i]) == isa[i]); return compiles - at; };
        CHECK(all() == 0 && missed == 0);
        f4sc_mark(true); // the player's marker is gone before another cache's load starts
        put("bench.off", 1);
        CHECK(!strcmp(f4sc_select(), "bench off") && !there("cache/loading"));
        f4sc_mark(true); CHECK(!there("cache/loading") && !there("bench/loading"));
        CHECK(all() == 16 && all() == 16 && entries(dir) == own && !there("bench"));
        unlink("bench.off"); put("bench.cold", 1);
        for (int r = 0; r < 2; r++)
        {
            const f4sc_counts a = f4sc_n;
            CHECK(!strcmp(f4sc_select(), "bench cold"));
            f4sc_mark(true); CHECK(there("bench/loading") && !there("cache/loading"));
            CHECK(all() == 16 && f4sc_n.stored == a.stored + 16 && f4sc_n.store_bytes > a.store_bytes && missed == 16 * (r + 1));
        }
        // what cannot be emptied, or looked at, is never called cold
        CHECK(mkdir("bench/0123456789abcdef/stuck.bin", 0777) == 0);
        CHECK(!strcmp(f4sc_select(), "bench cold, NOT empty") && entries("bench/0123456789abcdef") == 1);
        CHECK(rmdir("bench/0123456789abcdef/stuck.bin") == 0 && !strcmp(f4sc_select(), "bench cold"));
        CHECK(all() == 16);
        {
            struct rlimit was, low;
            CHECK(getrlimit(RLIMIT_NOFILE, &was) == 0);
            low = was; low.rlim_cur = 3; // stdio only: opendir fails, stat works
            CHECK(setrlimit(RLIMIT_NOFILE, &low) == 0);
            const char *const name = f4sc_select();
            CHECK(setrlimit(RLIMIT_NOFILE, &was) == 0);
            CHECK(!strcmp(name, "bench cold, NOT empty") && entries("bench/0123456789abcdef") == 16);
        }
        unlink("bench.cold"); put("bench.warm", 1);
        const f4sc_counts a = f4sc_n;
        CHECK(!strcmp(f4sc_select(), "bench warm") && !there("bench/loading"));
        CHECK(all() == 0 && f4sc_n.hits == a.hits + 16 && f4sc_n.load_bytes > a.load_bytes && missed == 48);
        // a bench load that never finished costs the bench cache only
        f4sc_mark(true); session();
        CHECK(f4sc_start(what, sizeof(what)) && !strstr(what, "EMPTIED") && entries(dir) == own);
        CHECK(strstr(f4sc_select(), "EMPTIED") && entries("bench/0123456789abcdef") == 0 && all() == 16);
        unlink("bench.warm");
        CHECK(!strcmp(f4sc_select(), "player's") && all() == 0 && entries(dir) == own && c0 >= 0);
        // the player's cache switched off: the bench still works, and after it the cache is off again
        put("off.flag", 1); session();
        CHECK(!f4sc_start(what, sizeof(what)) && !strcmp(f4sc_select(), "off") && all() == 16);
        put("bench.cold", 1); CHECK(!strcmp(f4sc_select(), "bench cold") && all() == 16 && all() == 0);
        unlink("bench.cold"); unlink("off.flag");
        CHECK(!strcmp(f4sc_select(), "off") && entries(dir) == own);
        f4sc_missed = nullptr; session();
        CHECK(f4sc_start(what, sizeof(what)));
    }

    // the size limit: the oldest go, down to 3/4
    for (int i = 0; i < 12; i++)
    {
        const std::string p = dir + "/z" + std::to_string(i) + ".bin";
        put(p, 100 * 1024);
        utimbuf t = {1000 + i, 1000 + i};
        utime(p.c_str(), &t);
    }
    session();
    CHECK(f4sc_start(what, sizeof(what)));
    CHECK(!there(dir + "/z0.bin") && there(dir + "/z11.bin") && there(key_path));
    uint32_t gone = 0;
    CHECK(f4sc_sweep(dir.c_str(), false, &gone) <= F4SC_MAX_BYTES / 4 * 3 && gone == 0);

    // off by the flag; off when it cannot be written: everything compiles, nothing fails
    put("off.flag", 0);
    session();
    CHECK(!f4sc_start(what, sizeof(what)) && pipeline(k[1]) == isa[1] && compiles == 1);
    unlink("off.flag");
    CHECK(system("rm -rf cache && touch cache") == 0);
    session();
    CHECK(!f4sc_start(what, sizeof(what)) && strstr(what, "cannot be written"));
    CHECK(pipeline(k[1]) == isa[1] && compiles == 1);
    f4sc_mark(true);
    // the directory goes away in the middle of a session: a compile, counted as not stored
    unlink("cache");
    session();
    CHECK(f4sc_start(what, sizeof(what)) && pipeline(k[1]) == isa[1]);
    CHECK(system("rm -rf cache && touch cache") == 0);
    CHECK(pipeline(k[2]) == isa[2] && compiles == 2);
    printf("shader_cache_test: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
