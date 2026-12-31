// SPDX-License-Identifier: GPL-3.0-only
#include "fg_snapshot_fixture.h"
#include <cmath>
#include <cstdarg>

static bool launch_ok;
static void f4fg_refuse(const char *, ...) { launch_ok = false; }
static void launch(uint32_t w, uint32_t h)
{
    launch_ok = true;
    const uint32_t z[] = {w, h, 2560, 1440};
#include "launch.inc"
}

static bool g_fg_ready = true;
static uint32_t views[3][8];
static bool mv_snapshot(uint32_t dst[3][8], uint64_t *)
{
    memcpy(dst, views, sizeof(views));
    return true;
}
#include "early.inc"

static void view(unsigned i, unsigned w, unsigned h)
{
    views[i][0] = 100 + i;
    views[i][1] = (w - 1) << 30;
    views[i][2] = ((w - 1) >> 2) | ((h - 1) << 14);
}
static void both(unsigned w, unsigned h)
{
    view(0, w, h);
    view(1, w, h);
}

// CPU reference for mvfg.comp PASS 0. Check ownership independently by projecting each source centre.
static void axis(unsigned n, unsigned cap)
{
    unsigned d = std::min(n, cap), seen = 0;
    auto lo = [=](unsigned o) { return (2 * o * n + d - 1) / (2 * d); };
    for (unsigned o = 0; o < d; ++o)
    {
        assert(lo(o) == seen && lo(o + 1) > seen && lo(o + 1) <= seen + 2);
        while (seen < lo(o + 1))
        {
            assert((2 * seen + 1) * d / (2 * n) == o);
            ++seen;
        }
    }
    assert(seen == n);
}

struct Tap { float x, y, d; };
struct Cell { Tap out; unsigned bad, longs, mvc; };
static Cell reduce(std::initializer_list<Tap> taps, unsigned x = 0, unsigned y = 0)
{
    Cell c = {{-10000, -10000, 0}, 0, 0, 0};
    float z = -1;
    for (auto v : taps)
    {
        bool sky = fabsf(v.x + 10000) < 1 && fabsf(v.y + 10000) < 1;
        bool bad = !std::isfinite(v.x) || !std::isfinite(v.y);
        float m2 = v.x * v.x + v.y * v.y;
        bool corrupt = !bad && !sky && m2 > 16000000;
        bool invalid = !std::isfinite(v.d) || v.d < 0 || v.d > 1;
        c.bad += bad;
        c.longs += !bad && m2 > 2560 * 2560;
        if ((corrupt || invalid) && ((x | y) & 3) == 0) c.mvc = 1;
        if (!bad && !corrupt && !invalid && v.d > z)
        {
            z = v.d;
            c.out = sky ? Tap{-10000, -10000, z} : Tap{v.x * .75f, v.y * .75f, z};
        }
    }
    return c;
}

static void reference()
{
    for (unsigned n = 256; n <= 2560; ++n) axis(n, FG_RW);
    for (unsigned n = 144; n <= 1440; ++n) axis(n, FG_RH);
    auto a = reduce({{1, 2, .1f}, {1, -2, .8f}, {9, 9, .8f}, {INFINITY, 0, 1}});
    assert(a.out.x == .75f && a.out.y == -1.5f && a.out.d == .8f && a.bad == 1 && !a.mvc);
    auto b = reduce({{-10000, -10000, 1}, {0, 0, 0}});
    assert(b.out.x == -10000 && b.out.y == -10000 && b.out.d == 1 && b.longs == 1 && !b.mvc);
    auto c = reduce({{NAN, 1, 1}, {1, 0, INFINITY}, {5000, 0, .9f}, {0, 0, NAN}}, 4, 8);
    assert(c.out.x == -10000 && c.out.y == -10000 && c.out.d == 0 && c.bad == 1 && c.longs == 1 && c.mvc == 1);
    assert(!reduce({{5000, 0, 1}}, 4, 7).mvc);
    assert(reduce({{5000, 0, 1}, {2, 3, 0}}).out.x == 1.5f);
    assert(FG_RW * FG_RH / 14400 == 144);
}

namespace resolve_test {
#include "default6.inc"
using VkPipeline = int;
static constexpr int VK_NULL_HANDLE = 0;
static int g_fg_pipe[7] = {0, 0, 0, 0, 0, 0, 1}, g_fg_pipe6_spec[] = {2, 3}, g_fg_default6[] = {4, 5, 6, 7};
static bool g_fg_pass6_nospec, g_fg_mvfg_nospec;
static uint32_t g_fg_pass6_spec_logged;
struct Push { uint32_t hud_mask, stale, half_; };
static int select_pipe(Push pc)
{
    const int pass = 6;
#include "resolve.inc"
    return pipe;
}
static void test()
{
    for (unsigned i = 0; i < 4; ++i)
    {
        Push pc{i < 2 ? 0xc0011201u : 0xc0011207u, 2048u | ((i & 1u) << 12), 0};
        const int stock = 2 + int(i / 2);
        g_fg_pass6_spec_logged = 0;
        const unsigned before = logs;
        assert(select_pipe(pc) == int(4 + i));
        assert(g_fg_pass6_spec_logged == (4u << i));
        assert(select_pipe(pc) == int(4 + i) && g_fg_pass6_spec_logged == (4u << i));
        assert(logs == before + 1);
        for (unsigned bit = 0; bit < 32; ++bit)
            assert(select_pipe({pc.hud_mask ^ (1u << bit), pc.stale, 0}) < 4);
        assert(select_pipe({pc.hud_mask, pc.stale ^ 2048u, 0}) == stock);
        assert(select_pipe({pc.hud_mask, pc.stale, 1}) == stock);
        g_fg_mvfg_nospec = true;
        assert(select_pipe(pc) == stock);
        g_fg_mvfg_nospec = false;
        g_fg_pass6_nospec = true;
        assert(select_pipe(pc) == 1);
        g_fg_pass6_nospec = false;
        g_fg_default6[i] = 0;
        g_fg_pass6_spec_logged = 0;
        assert(select_pipe(pc) == stock); // missing pipeline must never borrow the other X variant
        assert(g_fg_pass6_spec_logged == (1u << (i / 2)));
        g_fg_default6[i] = int(4 + i);
    }
}
} // namespace resolve_test

// The optional default-resolve pair: which format, how many compiles, and what is left after each failure.
namespace build6_test {
using VkPipeline = int;
using VkDevice = int;
using VkShaderModule = int;
using VkBool32 = uint32_t;
enum { VK_NULL_HANDLE = 0, VK_SUCCESS = 0, VK_TRUE = 1, VK_FALSE = 0 };
struct VkSpecializationMapEntry { uint32_t id, offset, size; };
struct VkSpecializationInfo { uint32_t n; const VkSpecializationMapEntry *map; size_t size; const void *data; };
struct VkComputePipelineCreateInfo { struct { int module; const VkSpecializationInfo *pSpecializationInfo; } stage; };
static const char *forced;
static bool sw_on(const char *p) { return forced && !strcmp(p, forced); }
static int registered, modules, live, fail_at, compiles;
static bool module_ok, g_fg_hdr, g_fg_hdr_voted, g_fg_mvfg_nospec, g_fg_pass6_nospec;
static int g_fg_hdr_votes;
static uint32_t last[5];
static int mvfg_registered_fmt(uint64_t *) { return registered; }
#define MVFG_SPV_RW 1920
static bool fg_module(VkDevice, int slot, int *out) { assert(slot == 15); modules += module_ok; *out = 9; return module_ok; }
static void vkDestroyShaderModule(int, int m, void *) { assert(m == 9); --modules; }
static void vkDestroyPipeline(int, int, void *) { --live; }
static int vkCreateComputePipelines(int, int, int, const VkComputePipelineCreateInfo *ci, void *, int *out)
{
    const VkSpecializationInfo &s = *ci->stage.pSpecializationInfo;
    assert(ci->stage.module == 9 && s.n == 5 && s.size == sizeof last);
    memcpy(last, s.data, sizeof last);
    assert(last[1] == 1 && last[2] == 0 && last[4] == uint32_t(compiles));
    assert(last[3] == (last[0] == 2 ? 0xc0011207u : 0xc0011201u));
    if (compiles++ == fail_at) return -1;
    ++live;
    *out = 100 + int(2 * (last[0] - 1) + last[4]);
    return 0;
}
using resolve_test::FG_DEFAULT_HUD;
#include "build6.inc"
static char message[256];
static void flog(const char *, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
}
static void test_logging()
{
    const char *L = "";
    const bool g_fg_mixed_wave = true;
    using resolve_test::g_fg_pass6_spec_logged;
#include "log6.inc"
    assert(strstr(message, "default6=0/2 (not compiled: nospec) wave32(4,12)=1"));
    for (bool disabled : {true, false})
    {
        forced = disabled ? "/data/ps5-fg-mvfg-nospec" : nullptr;
        g_fg_pass6_spec_logged = 0xffu;
#include "live6.inc"
        assert(g_fg_mvfg_nospec == disabled && !g_fg_pass6_spec_logged);
        assert(strstr(message, disabled ? "default resolve OFF" : "default resolve ON"));
        assert((strstr(message, "next MOTION build") != nullptr) == !disabled);
    }
}
static void build(int hdr, int fails = -1) // hdr: 0 / 1 the pair expected, -1 none
{
    compiles = 0, fail_at = fails;
    fg_default6_build(1, {});
    const int want = hdr < 0 ? 0 : 2;
    assert(compiles == want && !modules && live == int(g_fg_default6_n) && live == want - (fails >= 0));
    for (int i = 0; i < 4; ++i)
        assert(g_fg_default6[i] == (hdr >= 0 && i / 2 == hdr && i % 2 != fails ? 100 + i : 0));
}
static void test()
{
    module_ok = true;
    for (int hdr : {0, 1})
    {
        // settled: the detector, whatever is registered as 10-bit or not recorded; 8-bit registered is SDR
        g_fg_hdr_voted = true, g_fg_hdr = hdr != 0;
        for (int r : {1, -1, -2}) registered = r, build(hdr);
        registered = 0, build(0);
        // not settled: the registration alone; nothing recorded: SDR
        g_fg_hdr_voted = false, g_fg_hdr = false;
        registered = hdr, build(hdr);
        registered = -1, build(0);
        forced = hdr ? "/data/ps5-fg-hdr" : "/data/ps5-fg-sdr";
        registered = !hdr, build(hdr);
        assert(!strcmp(g_fg_default6_what, hdr ? "hdr" : "sdr"));
        for (int x : {0, 1}) build(hdr, x);
        for (bool *off : {&g_fg_mvfg_nospec, &g_fg_pass6_nospec}) *off = true, build(-1), *off = false; // frees the last pair
        assert(!strcmp(g_fg_default6_what, "not compiled: nospec"));
        test_logging();
        forced = nullptr;
    }
    registered = 1, g_fg_hdr_voted = true, g_fg_hdr_votes = 1; // a change is pending: not settled
    build(1);
    module_ok = false, compiles = 0;
    fg_default6_build(1, {});
    assert(!compiles && !live && !g_fg_default6_n && !modules);
}
} // namespace build6_test

int main()
{
    resolve_test::test();
    build6_test::test();
    reference();
    uint32_t w, h;
    auto allowed = [&] { return fg_render_size(views, &w, &h); };
    for (int gen : {GEN_MOTION, GEN_XRS})
    {
        run = gen;
        for (unsigned width : {256u, 1280u, 1920u, 2240u, 2560u})
        {
            launch(width, width * 9 / 16);
            assert(launch_ok);
            both(width, width * 9 / 16);
            assert(allowed() && menu_f4fg_mult() == 2);
        }
        launch(2576, 1449);
        assert(!launch_ok);
        launch(2560, 1424);
        assert(!launch_ok);
        both(2576, 1449);
        assert(!allowed() && menu_f4fg_mult() == 5);
        both(2560, 1440);
        view(1, 1920, 1080);
        assert(!allowed());
        view(1, 2560, 1472);
        assert(!allowed());
        both(1920, 1088);
        assert(!allowed());
        both(240, 135);
        assert(!allowed());
        for (int i : {0, 1})
        {
            both(1920, 1080);
            views[i][0] = 0;
            assert(!allowed());
        }
    }

    fg_push pc;
    for (unsigned frame = 1; frame <= 6; ++frame)
    {
        bool reduced = frame == 3 || frame == 4;
        both(reduced ? 2560 : 1920, reduced ? 1440 : 1080);
        passes.clear();
        assert(record_motion(views, frame - 1));
        assert(passes.size() == 2 && passes[0].pc.stale == 8192 && passes[0].w == 8 && passes[0].h == 8);
        const auto &p = passes[1];
        assert(p.pc.seq == frame - 1 && p.w == 1920 && p.h == 1080);
        assert(p.pc.rw == (reduced ? 2560u : 1920u) && p.pc.rh == (reduced ? 1440u : 1080u));
        assert(g_fg_rw == p.pc.rw && g_fg_rh == p.pc.rh);
        assert(g_fg_slot_seq[frame % 3] == frame && g_fg_src_w[frame % 3] == p.pc.rw);
        assert(bool(p.pc.stale & 2) == (frame == 3 || frame == 5));
        assert(fg_gen_size(frame, pc) == (frame % 2 == 0));
        if (frame % 2 == 0) assert(pc.rw == 1920 && pc.rh == 1080 && pc.s == 2 && pc.s * .75f == 1.5f);
        if (reduced)
        {
            assert(!fsr3_snapshot_matches(1920, 1080, frame % 3, frame - 1));
            assert(!fsr3_snapshot_matches(2560, 1440, frame % 3, frame - 1));
            assert(prepare(views, frame - 1, false) && !from_snap_seen && bound == 3);
            assert(!fg_snap(0, views, frame - 1, pc) && !g_fg_size_blocked); // optional Guard
        }
    }
    assert(!fg_gen_size(3, pc)); // slot reused
    for (int mode : {1, 2})
    {
        g_mv_pssr = mode == 1;
        g_es_fb = taa_switch = mode == 2;
        es_select_mode();
        assert(fg_snap_only() == mode);
        g_es_last_hit = 9;
        both(2560, 1440);
        passes.clear();
        assert(!es_record(0, 10) && !record_motion(views, 9) && passes.empty() && menu_f4fg_mult() == 5);
        both(1920, 1080);
        assert(es_record(0, 9) && es_record(0, 10));
        assert(!fg_use_early(views, 9, false)); // command not yet built
        g_fg_early_ready[0] = g_fg_early_ready[1] = true;
        g_es_inserted[0] = 9;
        g_es_inserted[1] = 7;
        assert(!fg_gen_size(10, pc)); // old insertion at the same ring index
        g_es_inserted[1] = 10;
        assert(fg_gen_size(10, pc));
        passes.clear();
        assert(record_motion(views, 9) && passes.size() == 1 && passes[0].pc.stale == 4);
        views[1][0]++;
        passes.clear();
        for (unsigned i = 0; i < FG_SNAP_MISS_RUN; ++i) assert(!record_motion(views, 9));
        assert(passes.empty() && menu_f4fg_mult() == 9 && !prepare(views, 9, true) && !bound);
        views[1][0]--;
        assert(record_motion(views, 9) && menu_f4fg_mult() == 2);
    }
    puts("MOTION 1440p PASS: partition, signed MV, sky, MVC, live/early admission, CUT, ring, Guard and FSR3");
}
