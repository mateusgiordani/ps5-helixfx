// SPDX-License-Identifier: GPL-3.0-only
#include "fg_snapshot_fixture.h"
#include <cmath>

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

int main()
{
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
