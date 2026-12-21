// SPDX-License-Identifier: GPL-3.0-only
// Host test of fsr4_f4.inc's f4_build_tick (cut out by run_build_tick_test.sh) with a made-up clock and build steps.
#include <cstdio>
#include <cstring>
#define F4SC_ROOT "cache"
#define F4SC_TAG "0123456789abcdef"
#include "../shader_cache.h"
#include "../f4_stream.h"
#include "../f4_load.h"
extern "C" bool ps5vk_shader_cache_load(const void *, void *) { return false; }
extern "C" void ps5vk_shader_cache_store(const void *, const void *) {}
#define F4_RING 8u
enum { F4P_NONE = 0, F4P_BUILDING, F4P_READY, F4P_DRAINING };
struct f4_variant { const char *name; int family, nk; };
static f4_variant f4_var_tab[] = {{"HX", 2, 16}, {"FULL", 1, 14}};
static struct { int var, step, phase; uint64_t bytes; } g_f4;
static f4sc_counts g_f4_cache0;
static uint64_t now_ns = 0;
static uint64_t f4_ns(void) { return now_ns; }
static char g_log[4096];
#define F4L(...) do { const size_t at = strlen(g_log); if (at < 3000) (void)snprintf(g_log + at, sizeof(g_log) - at, __VA_ARGS__); } while (0)
static uint64_t kernel_ns = 0;
static int fail_at = -1, steps_run = 0;
static void f4_build_step(void); // the test's own, below
static int f4_build_steps(const f4_variant &V) { return V.nk + (V.family == 2 ? 2 + (int)F4_RING : 2); }
static bool g_stopped = false;
struct lsfg_heap_space_t { size_t kernel, tails, freed, live, peak; int chunks; };
static void lsfg_heap_space(lsfg_heap_space_t *s) { *s = {}; s->kernel = 144u << 20; }
static void lsfg_heap_mark(void) {}
static uint64_t kfree = 200u << 20;
static void f4_kernel_free(uint64_t *big, uint64_t *sum) { *big = *sum = kfree; }
static bool g_f4_drv_dbg = false;
#include "tick.inc"
static void f4_build_step(void)
{
    const f4_variant &V = f4_var_tab[g_f4.var];
    const int k = g_f4.step++;
    steps_run++;
    now_ns += k < V.nk ? kernel_ns : 200000;
    kfree = (k == 3 ? 150u : 190u) << 20; // a dip after one step
    if (k == fail_at) { f4_load_failed("a shader did not compile"); f4sc_mark(false); g_f4.phase = F4P_NONE; g_f4.step = 0; return; }
    if (k + 1 == f4_build_steps(V)) { g_f4.phase = F4P_READY; __atomic_store_n(&g_f4_load.state, F4L_READY, __ATOMIC_RELEASE); }
}
static int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool marker(void) { struct stat st; return stat("cache/loading", &st) == 0; }
static int build(int var, uint64_t kernel, int fail, uint64_t *longest)
{
    g_f4 = {var, 0, F4P_BUILDING, 0};
    kernel_ns = kernel, fail_at = fail, steps_run = 0, *longest = 0;
    int ticks = 0;
    g_log[0] = 0;
    while (g_f4.phase == F4P_BUILDING && ticks < 1000)
    {
        const uint64_t a = now_ns;
        f4_build_tick();
        ticks++;
        if (now_ns - a > *longest) *longest = now_ns - a;
        if (g_f4.phase == F4P_BUILDING) CHECK(marker());
        now_ns += 20000000; // the worker's wait with no frame generated
    }
    return ticks;
}
int main()
{
    char what[256];
    CHECK(f4sc_start(what, sizeof(what)));
    CHECK(f4_build_wanted(3, 2, true, 4, 4));
    CHECK(!f4_build_wanted(0, 2, true, 4, 4)); // TAA during load
    CHECK(!f4_build_wanted(2, 2, true, 4, 4)); // stale key after mode change
    CHECK(!f4_build_wanted(3, 2, false, 4, 4));
    CHECK(!f4_build_wanted(3, 2, true, 5, 4));
    CHECK(!f4_build_wanted(3, 2, true, -1, 4));
    uint64_t longest;
    for (int var = 0; var < 2; var++)
    {
        const int steps = f4_build_steps(f4_var_tab[var]);
        const int cold = build(var, 150000000, -1, &longest);
        CHECK(g_f4.phase == F4P_READY && steps_run == steps && longest < 155000000);
        CHECK(cold == f4_var_tab[var].nk + 1);         // one compile a tick; the short steps together
        const int hot = build(var, 1000000, -1, &longest);
        CHECK(g_f4.phase == F4P_READY && steps_run == steps && longest <= 5000000 && hot <= 5 && strstr(g_log, "LOAD"));
        CHECK(strstr(g_log, "LOADMEM cache player's") && strstr(g_log, "150.0 at the least") && strstr(g_log, "190.0 now"));
        g_stopped = true; // no frames to show: a longer tick, never past its budget and one step
        const int idle = build(var, 1000000, -1, &longest);
        CHECK(g_f4.phase == F4P_READY && steps_run == steps && longest <= 17000000 && idle <= 2 && idle <= hot);
        const int slow = build(var, 25000000, -1, &longest);
        CHECK(slow == f4_var_tab[var].nk + 1 && longest < 30000000);
        g_stopped = false;
        printf("%s: no frames shown: %d ticks with cached shaders\n", f4_var_tab[var].name, idle);
        printf("%s: %d steps; ticks: %d compiled, %d with cached shaders\n", f4_var_tab[var].name, steps, cold, hot);
        for (int f = 0; f < steps; f++)                // a failure at any step ends the build there
        {
            build(var, 1000000, f, &longest);
            CHECK(g_f4.phase == F4P_NONE && steps_run == f + 1 && g_f4_load.state == F4L_FAILED && !marker());
        }
        build(var, 1000000, -1, &longest);             // and the next one works
        CHECK(g_f4.phase == F4P_READY && g_f4_load.state == F4L_READY && marker());
        f4sc_mark(false);
    }
    printf("build_tick_test: %s\n", fails ? "FAIL" : "all checks passed");
    return fails != 0;
}
