// SPDX-License-Identifier: GPL-3.0-only
// FSR3 at 1440p (v1.4.6): fi_mv_prep's partition, and the production admission code (fsr3.inc, mvfg.inc, menu.inc,
// extracted by run_fsr3_prep_partition_test.sh) with the real timing: chain seq is recorded right after flip seq,
// when es_build(seq+1) has tagged the slot but the game has not reached PSSR in frame seq+1 yet - g_es_last_hit is
// seq (or older), never seq+1.
#include "fg_snapshot_fixture.h"

static void axis(unsigned grid, unsigned minimum)
{
    for (unsigned src = minimum; src <= 3 * grid; ++src)
    {
        auto lo = [=](unsigned o) { return (2 * o * src + grid - 1) / (2 * grid); };
        assert(lo(0) == 0 && lo(grid) == src);
        std::vector<unsigned> hits(src);
        for (unsigned o = 0; o < grid; ++o)
        {
            const unsigned count = lo(o + 1) - lo(o);
            assert(count <= 3);
            for (unsigned q = lo(o); q < lo(o + 1); ++q)
                assert((2 * q + 1) * grid / (2 * src) == o);
            const bool wide = src >= 2 * grid;
            for (unsigned t = 0; t < (wide ? count : 2); ++t)
            {
                const unsigned old = unsigned((o + t * 0.5f + 0.25f) * (float(src) / grid));
                const unsigned q = wide ? lo(o) + t : std::min(old, src - 1);
                assert(q < src);
                if (src == 2 * grid)
                    assert(lo(o) == 2 * o && count == 2 && q == old);
                ++hits[q];
            }
        }
        for (unsigned n : hits)
            assert(src >= 2 * grid ? n == 1 : n >= 1); // legacy quarter taps may repeat
    }
}

int main()
{
    for (unsigned grid : {960u, 1280u}) axis(grid, 256);
    for (unsigned grid : {540u, 720u}) axis(grid, 144);
    uint32_t words[3][8] = {}, w, h;
    auto view = [&](int i, unsigned x, unsigned y) {
        words[i][0] = 100 + i;
        words[i][1] = (x - 1) << 30;
        words[i][2] = ((x - 1) >> 2) | ((y - 1) << 14);
    };
    auto both = [&](unsigned x, unsigned y) { view(0, x, y); view(1, x, y); };
    auto motion = [&] { return fg_render_size(words, &w, &h); };
    bool same = false;
    auto fsr3 = [&] { return fg_render_size_cap(words, &w, &h, FSR3_LIVE_RW, FSR3_LIVE_RH,
                                                &g_fsr3_size_blocked, "fsr3", &same); };
    /* the slot es_build(seq+1) tagged before chain seq: frame 7 in slot 1, for the chain of 6 */
    auto tag_slot = [&](uint64_t frame, unsigned x, unsigned y) {
        g_fg_slot_seq[frame % 3] = frame;
        g_fg_early_ready[frame % 3] = true;
        memcpy(g_fg_early_views[frame % 3], words, sizeof(g_fg_early_views[0]));
        g_fg_src_w[frame % 3] = x;
        g_fg_src_h[frame % 3] = y;
        g_fg_slot_w[frame % 3] = x;
        g_fg_slot_h[frame % 3] = y;
    };

    /* 1. base PS5 1440p: live MOTION and FSR3 run; one log line each, no ping-pong */
    both(2560, 1440);
    for (int i = 0; i < 5; ++i)
    {
        assert(motion() && !g_fg_size_blocked);
        assert(fsr3() && same && !g_fsr3_size_blocked);
    }
    assert(logs == 2);
    fg_push empty;
    assert(!fg_gen_size(6, empty));
    for (int gen : {GEN_MOTION, GEN_XRS, GEN_FSR3, GEN_LSFG, GEN_LSFG4})
    {
        run = gen;
        assert(menu_f4fg_mult() == 2);
    }
    run = GEN_FSR3;
    g_gens = 2;
    assert(menu_f4fg_mult() == 3);
    /* a stale 1080p slot after a live 1080p -> 1440p switch: never read, the live views are (pass 11 / 21) */
    tag_slot(7, 1920, 1080);
    g_es_last_hit = 6;
    assert(!fsr3_snapshot_matches(w, h, 1, 6));
    for (bool x4 : {false, true})
        assert(prepare(words, 6, x4) && bound == 3 && !from_snap_seen);
    assert(!fsr3_snapshot_matches(1280, 720, 1, 6));
    assert(fsr3_snapshot_matches(1920, 1080, 1, 6));
    tag_slot(4, 1920, 1080); /* slot 1 holds an older frame: no snapshot for frame 7 */
    assert(!fsr3_snapshot_matches(1920, 1080, 1, 6));

    /* 2. extents: live FSR3 needs equal extents; a depth that covers the motion keeps MOTION (and the snapshot) */
    view(1, 2561, 1440);
    assert(fsr3() && !same && !g_fsr3_size_blocked);
    assert(!prepare(words, 6, false) && !bound && g_fsr3_last_seq == ~0ull); // no live prep on unequal extents
    view(1, 1920, 1080);
    assert(!fsr3()); // a smaller depth is never read
    both(2560, 1441);
    assert(!fsr3() && g_fsr3_size_blocked && menu_f4fg_mult() == 5);
    both(2561, 1440);
    assert(!fsr3() && g_fsr3_size_blocked);
    both(1920, 1080);
    view(1, 2560, 1440);
    assert(motion() && !g_fg_size_blocked); // MOTION: padded depth read as before 1.4.6
    view(1, 1600, 900);
    assert(!motion());

    /* 3. Pro PSSR: the ring is the limit, FSR3 reads the early snapshot only */
    g_mv_pssr = true;
    both(2560, 1440);
    assert(!motion() && !fsr3() && g_fg_size_blocked && g_fsr3_size_blocked);
    assert(w == 2560 && h == 1440 && menu_f4fg_mult() == 8);
    lsfg_offered = false;
    assert(menu_f4fg_mult() == 5);
    lsfg_offered = true;
    both(2048, 100);
    assert(!motion() && !fsr3() && w == 2048 && h == 100);
    both(1280, 1200);
    assert(!motion() && !fsr3() && w == 1280 && h == 1200);
    both(1920, 1080);
    view(1, 1280, 720);
    assert(!motion() && !fsr3());
    assert(!prepare(words, 6, false) && !bound);
    /* M1: <= 1080p with the slot tagged by es_build(7) and the game not at frame 7's PSSR yet (last hit 6, or a
     * few frames older: es_early's window) - pass 17 / 24, never the live views */
    for (unsigned sz : {1920u, 1344u})
    {
        const unsigned szh = sz == 1920u ? 1080u : 756u;
        both(sz, szh);
        tag_slot(7, sz, szh);
        assert(fsr3() && same && !g_fsr3_size_blocked);
        for (bool x4 : {false, true})
            for (uint64_t hit : {6ull, 5ull, 3ull})
            {
                g_es_last_hit = hit;
                assert(prepare(words, 6, x4) && !bound && from_snap_seen);
            }
    }
    assert(menu_f4fg_mult() == 3 && !g_fsr3_snap_missing);
    /* the slot of another size (1344x756 kept, 1920x1080 now), an untagged slot, or no recent hit: real frames */
    both(1920, 1080);
    tag_slot(7, 1344, 756);
    g_es_last_hit = 6;
    assert(!prepare(words, 6, false) && !bound && g_fsr3_last_seq == ~0ull);
    tag_slot(7, 1920, 1080);
    g_es_last_hit = 2; // 2 + 4 < 7: es_early says the early snapshots stopped
    assert(!prepare(words, 6, false) && !bound);
    g_es_last_hit = 6;
    g_es_hooked = false;
    assert(!prepare(words, 6, true) && !bound);
    g_es_hooked = true;
    tag_slot(4, 1920, 1080);
    assert(!prepare(words, 6, false) && !bound);

    /* S2: a run of PSSR blocks without an early snapshot (/data/ps5-fg-noearlysnap): NO EARLY SNAPSHOT, logged once */
    tag_slot(7, 1920, 1080);
    assert(prepare(words, 6, false) && from_snap_seen); // a snapshot block: the run starts again
    g_es_on = false;
    nosnap_logs = 0;
    for (uint32_t i = 0; i < 40; ++i)
    {
        assert(!prepare(words, 6, false) && !bound);
        assert(g_fsr3_snap_missing == (i + 1u >= FG_SNAP_MISS_RUN));
    }
    assert(nosnap_logs == 1 && menu_f4fg_mult() == 9);
    run = GEN_LSFG;
    assert(menu_f4fg_mult() == 3); // LSFG has no snapshot rule
    run = GEN_FSR3;
    g_es_on = true;
    assert(prepare(words, 6, false) && from_snap_seen && !g_fsr3_snap_missing && menu_f4fg_mult() == 3);
    g_es_on = false;
    for (uint32_t i = 0; i < 2 * FG_SNAP_MISS_RUN; ++i)
        assert(!prepare(words, 6, false));
    assert(g_fsr3_snap_missing && nosnap_logs == 1); // once a session
    g_es_on = true;
    /* MOTION's own blocks (fg_snap(..., true)) under PSSR without an early snapshot: the same state, its own flag */
    run = GEN_MOTION;
    assert(motion() && menu_f4fg_mult() == 3);
    for (uint32_t i = 0; i < FG_SNAP_MISS_RUN; ++i)
        fg_snap_note(true, &g_fg_snap_miss_run, &g_fg_snap_missing, &g_fg_snap_miss_said, "mvfg");
    assert(g_fg_snap_missing && menu_f4fg_mult() == 9 && nosnap_logs == 2);
    fg_snap_note(false, &g_fg_snap_miss_run, &g_fg_snap_missing, &g_fg_snap_miss_said, "mvfg");
    assert(!g_fg_snap_missing && menu_f4fg_mult() == 3);
    run = GEN_FSR3;
    g_mv_pssr = false;

    /* S4: the Pro's TAA mode (early snapshot after the TAA apply): as PSSR - the ring, snapshot only */
    taa_switch = true;
    es_select_mode();
    g_es_fb = true;
    both(2560, 1440);
    assert(!fsr3() && g_fsr3_size_blocked && menu_f4fg_mult() == 8);
    both(1920, 1080);
    tag_slot(7, 1920, 1080);
    g_es_last_hit = 6;
    assert(prepare(words, 6, false) && !bound && from_snap_seen);
    g_es_last_hit = 1;
    assert(!prepare(words, 6, false) && !bound); // never the reused live images
    g_es_last_hit = 6;
    assert(prepare(words, 6, false) && from_snap_seen); // finish the preceding miss run
    // PSSR and both TAA selectors must refuse live views regardless of capture readiness.
    for (int mode = 0; mode < 3; ++mode)
        for (int failure = 0; failure < 3; ++failure)
        {
            g_mv_pssr = mode == 0;
            taa_switch = mode == 1;
            taa_preset = mode == 2;
            es_select_mode();
            g_es_on = failure != 0;
            g_es_last_hit = failure == 1 ? 1 : 6;
            g_es_hooked = failure != 2;
            g_es_fb = mode != 0 && g_es_hooked;
            assert(fg_snap_only() == (mode ? 2 : 1) && !es_early(6));
            both(2560, 1440);
            assert(!prepare(words, 6, false) && !bound && g_fsr3_size_blocked);
            both(1920, 1080);
            tag_slot(7, 1920, 1080);
            fg_push guard;
            for (int n = 0; n < 30; ++n)
                assert(!fg_snap(0, words, 6, guard)); // LSFG guard never advances MOTION accounting
            assert(!g_fg_snap_miss_run && !g_fg_snap_missing);
            for (int n = 1; n <= 30; ++n)
            {
                run = GEN_MOTION;
                assert(!record_motion(words, 6) && !live_calls);
                assert((menu_f4fg_mult() == 9) == (n == 30));
                run = GEN_FSR3;
                assert(!prepare(words, 6, n % 2) && !bound);
                assert((menu_f4fg_mult() == 9) == (n == 30));
            }
            g_es_on = g_es_hooked = true;
            g_es_fb = mode != 0;
            g_es_last_hit = 6;
            run = GEN_MOTION;
            assert(record_motion(words, 6) && !live_calls && !g_fg_snap_missing && menu_f4fg_mult() == 3);
            run = GEN_FSR3;
            assert(prepare(words, 6, false) && from_snap_seen && !bound && menu_f4fg_mult() == 3);
        }
    assert(nosnap_logs == 2);
    g_es_last_hit = 0;
    g_mv_pssr = g_es_fb = taa_switch = taa_preset = false;
    es_select_mode();
    assert(prepare(words, 6, false) && bound == 3 && !from_snap_seen); // base / GAME TAA: live

    both(1344, 756);
    assert(motion() && fsr3() && !g_fg_size_blocked && !g_fsr3_size_blocked);
    puts("FSR3 partition, live/snapshot admission (record-time timing), PSSR / TAA mode, NO EARLY SNAPSHOT and menu passed");
}
