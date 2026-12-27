// SPDX-License-Identifier: GPL-3.0-only
/* Host test of v1.4.3b's fast switching (run_ab_compare_test.sh): the rules of fsr4/ab_compare.h, then the console code
 * that uses them, cut out of the sources: ul_switch_mode (upscale_live.inc), and f4_selected_mode, f4_handoff,
 * f4_hold_fg_waits (fsr4_f4.inc). The clock is in ns. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <set>
#include <string>

#include "../ab_compare.h"

static int g_checks = 0;
#define CHECK(c)                                                    \
    do                                                              \
    {                                                               \
        g_checks++;                                                 \
        if (!(c))                                                   \
        {                                                           \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c);    \
            exit(1);                                                \
        }                                                           \
    } while (0)

static const uint64_t S = 1000000000ull, MS = 1000000ull;
static const uint64_t MIB = 1ull << 20;

/* ---- the console's side ---- */
#define G6_FSR4_F4 1
#define G6_FSR4_FG 1
#define G6_HELIXSR_BYOF 1
#define G6_HELIXSR_K_BYOF 1
#define NS_TO_TSC(ns) (ns)
#define TSC_NS(a, b) ((b) - (a))
#define UL_FLAG_720 "720"
#define UL_FLAG_1080 "1080"
#define UL_FLAG_OUT4K "out4k"
#define UL_FLAG_TAA "taa"
#define HXK_HYBRID_FLAG "hybrid"
#define HXK_BYOF_FLAG "k"
#define HX_BYOF_FLAG "e"
#define F4_FLAG_FULL "fsr4full"
#define F4_FLAG "fsr4"
#define F4_FLAG_RUN_TAA "run-taa"
#define F4FG_FLAG "f4fg"
#define UL_OUT4K 0x10u
#define UL_OUT1440 0x20u
#define UL_4K_KEEP_IS_1080 (!G6_FSR4_F4)
#define UL_POST_1440 0x3f2aaaabu
enum
{
    UL_KEEP,
    UL_1080,
    UL_720
};
enum
{
    F4Q_G_IDLE,
    F4Q_G_STEP1,
    F4Q_G_WAITK,
    F4Q_G_OPEN
};
enum
{
    F4FG_LIVE_OFF,
    F4FG_LIVE_ON,
    F4FG_LIVE_STOPPING,
    F4FG_LIVE_SWITCHING
};
enum
{
    F4S_MS_NONE,
    F4S_MS_WAIT,
    F4S_MS_WAIT4K,
    F4S_MS_LIVE,
    F4S_MS_OFF
};
enum
{
    GEN_MOTION,
    GEN_FSR3,
    GEN_LSFG
};
static const uint32_t UL_RENDER_BITS[3] = {0, 0x3f000000u, 0x3eaaaaabu};
static uint64_t g_now = 1000 * S;
static uint64_t tsc() { return g_now; }
static std::set<std::string> g_sw;
static bool sw_on(const char *n) { return g_sw.count(n) != 0; }

static int g_f4q_step_r = -1, g_f4q_4k_go = 0, g_f4q_gate = F4Q_G_IDLE;
static bool g_ul_out_ok = true;
static int g_ul_out_can = 1;
static uint32_t g_ul_applied = 0;
static uint32_t g_ul_boot_s90 = 0x3f2aaaabu, g_ul_boot_s94 = UL_POST_1440;
static ab_one_reset g_ul_one_reset = {};
#include "switch_mode.inc"

static ab_compare g_ab = {};
static int g_f4_live_var = -1, g_f4_flag = 0, g_f4_skiptaa = 0;
static uint64_t g_f4_last_skip = 0;
static struct
{
    uint64_t calls;
} g_f4c;
static bool g_f4_reset_pending = false;
static bool g_k_changing = false;
static bool hxk_format_changed(int) { return g_k_changing; }
static int g_f4n_gave = 0, g_f4fg_on = 0, g_f4fg_retrying = 0, g_f4fg_low_memory = 0;
static int g_f4fg_live_state = F4FG_LIVE_OFF;
static int g_run = GEN_MOTION, g_lsfg_state = F4S_MS_LIVE, g_fsr3_state = F4S_MS_LIVE;
static int f4o_menu_run() { return g_run; }
static bool md_is_lsfg(int g) { return g == GEN_LSFG; }
static int f4t_menu_gen() { return g_lsfg_state; }
static int f4s_menu_state() { return g_fsr3_state; }
#include "mode.inc"

/* ---- A. the warm hold ---- */
static int hold(ab_hold &h, uint64_t now, bool idle = true, bool cmp = false, bool fg = false, uint64_t room = 500 * MIB)
{
    return ab_hold_step(h, idle, cmp, fg, room, now, AB_GRACE_NS, AB_HOLD_NS);
}
static void test_hold()
{
    ab_hold h = {};
    const uint64_t t = 100 * S;
    for (uint64_t d = 0; d < 60 * S; d += 500 * MS)
        CHECK(hold(h, t + d) == AB_HOLD_KEEP);
    CHECK(hold(h, t + 60 * S) == AB_HOLD_TIME);
    CHECK(hold(h, t + 61 * S) == AB_HOLD_TIME); /* a staged chain: asked again at the next poll */
    /* the model again before the time is up: a full minute the next time */
    CHECK(hold(h, t + 62 * S, false) == AB_HOLD_KEEP && !h.run);
    CHECK(hold(h, t + 63 * S) == AB_HOLD_KEEP && hold(h, t + 122 * S) == AB_HOLD_KEEP);
    CHECK(hold(h, t + 123 * S) == AB_HOLD_TIME);
    /* early: frame generation, short memory - after the grace, never in it */
    h = {};
    CHECK(hold(h, t, true, false, true, 0) == AB_HOLD_KEEP);
    CHECK(hold(h, t + 2 * S - 1, true, false, true, 0) == AB_HOLD_KEEP);
    CHECK(hold(h, t + 2 * S, true, false, true, 0) == AB_HOLD_FG);
    CHECK(hold(h, t + 2 * S, true, false, false, 80 * MIB - 1) == AB_HOLD_MEMORY);
    CHECK(hold(h, t + 2 * S, true, false, false, 80 * MIB) == AB_HOLD_KEEP);
    /* comparing: kept whatever the memory says, and the count starts over after it */
    CHECK(hold(h, t + 90 * S, true, true, true, 0) == AB_HOLD_KEEP && !h.run);
    CHECK(hold(h, t + 91 * S, true, false, true, 0) == AB_HOLD_KEEP);
    CHECK(hold(h, t + 93 * S, true, false, true, 0) == AB_HOLD_FG);
    /* the clock steps back: the hold starts over, no wrap into "long ago" */
    h = {};
    CHECK(hold(h, t) == AB_HOLD_KEEP && hold(h, t - 5) == AB_HOLD_KEEP && h.t0 == t - 5);
    CHECK(hold(h, 0, true, false, true, 0) == AB_HOLD_KEEP && h.t0 == 0);
    CHECK(hold(h, 2 * S, true, false, true, 0) == AB_HOLD_FG);
}

static void test_fg_waits()
{
    g_sw = {};
    CHECK(!f4_hold_fg_waits()); /* not asked */
    g_sw = {F4FG_FLAG};
    CHECK(f4_hold_fg_waits()); /* asked, no store yet */
    g_f4n_gave = 1;
    CHECK(!f4_hold_fg_waits()); /* given up for 4K: it will not take the memory */
    g_f4n_gave = 0, g_f4fg_on = 1;
    for (int st : {F4FG_LIVE_OFF, F4FG_LIVE_STOPPING, F4FG_LIVE_SWITCHING})
    {
        g_f4fg_live_state = st;
        CHECK(f4_hold_fg_waits());
    }
    g_f4fg_live_state = F4FG_LIVE_ON;
    CHECK(!f4_hold_fg_waits());
    g_f4fg_retrying = 1;
    CHECK(f4_hold_fg_waits());
    g_f4fg_retrying = 0, g_f4fg_low_memory = 1;
    CHECK(f4_hold_fg_waits());
    g_f4fg_low_memory = 0;
    for (int st = F4S_MS_NONE; st <= F4S_MS_OFF; st++)
    {
        const bool waits = st == F4S_MS_WAIT || st == F4S_MS_WAIT4K;
        g_lsfg_state = g_fsr3_state = F4S_MS_LIVE;
        g_run = GEN_LSFG, g_lsfg_state = st;
        CHECK(f4_hold_fg_waits() == waits);
        g_lsfg_state = F4S_MS_LIVE, g_run = GEN_FSR3, g_fsr3_state = st;
        CHECK(f4_hold_fg_waits() == waits);
        g_run = GEN_MOTION; /* it builds nothing of its own */
        CHECK(!f4_hold_fg_waits());
    }
}

/* ---- B. the compare button ---- */
static void test_compare()
{
    const uint32_t R1 = 1, L1 = 2, PAD = 4, CROSS = 8;
    CHECK(ab_compare_button(R1, R1, R1, L1 | PAD));
    CHECK(ab_compare_button(R1, R1 | CROSS, R1, L1 | PAD));
    CHECK(!ab_compare_button(R1, R1 | L1, R1, L1 | PAD));
    CHECK(!ab_compare_button(R1, R1 | PAD, R1, L1 | PAD));
    CHECK(!ab_compare_button(0, R1, R1, L1 | PAD)); /* held, not pressed */

    ab_compare c = {};
    const uint64_t t = 50 * S;
    CHECK(ab_compare_press(c, false, 3, t) == AB_CMP_REFUSED && !ab_compare_on(c));
    CHECK(!ab_compare_over(c, false, true, 9, false, 0, AB_COMPARE_NS)); /* off: nothing to end */
    CHECK(ab_compare_press(c, true, 3, t) == AB_CMP_ON && ab_compare_on(c));
    CHECK(!ab_compare_over(c, true, false, 3, true, t, AB_COMPARE_NS));
    CHECK(!ab_compare_over(c, true, false, 3, true, t + 60 * S - 1, AB_COMPARE_NS));
    CHECK(ab_compare_over(c, true, false, 3, true, t + 60 * S, AB_COMPARE_NS));
    CHECK(!ab_compare_over(c, true, false, 3, true, t - 10, AB_COMPARE_NS)); /* another core's clock */
    CHECK(ab_compare_over(c, false, false, 3, true, t, AB_COMPARE_NS));      /* the menu closed */
    CHECK(ab_compare_over(c, true, true, 3, true, t, AB_COMPARE_NS));        /* a reset on its way */
    CHECK(ab_compare_over(c, true, false, 4, true, t, AB_COMPARE_NS));       /* ... or been and gone */
    CHECK(ab_compare_over(c, true, false, 3, false, t, AB_COMPARE_NS));      /* no chain to come back to */
    /* off again, also when nothing is ready any more */
    CHECK(ab_compare_press(c, false, 3, t + S) == AB_CMP_OFF && !ab_compare_on(c));
}

static void test_override()
{
    /* every pick, compared: GAME TAA shows, the pick and the switches stay */
    const struct
    {
        std::set<std::string> sw;
        int mode;
    } picks[] = {{{}, 0},
                 {{UL_FLAG_TAA}, 0},
                 {{UL_FLAG_TAA, F4_FLAG}, 1},
                 {{UL_FLAG_TAA, F4_FLAG_FULL}, 2},
                 {{UL_FLAG_TAA, HX_BYOF_FLAG}, 3},
                 {{UL_FLAG_TAA, HXK_BYOF_FLAG}, 4},
                 {{UL_FLAG_TAA, HXK_HYBRID_FLAG}, 5},
                 {{HXK_HYBRID_FLAG}, 0}};
    for (const auto &p : picks)
    {
        g_sw = p.sw;
        g_ab = {};
        CHECK(f4_selected_mode() == p.mode && f4_picked_mode() == p.mode);
        CHECK(ab_compare_press(g_ab, true, 0, g_now) == AB_CMP_ON);
        CHECK(f4_selected_mode() == 0 && f4_picked_mode() == p.mode && g_sw == p.sw);
        ab_compare_end(g_ab);
        CHECK(f4_selected_mode() == p.mode);
    }

    /* the way to GAME TAA: with SKIP its history is old, so it runs beside the model first, for more than 8 calls */
    g_sw = {UL_FLAG_TAA, HXK_HYBRID_FLAG};
    g_f4_live_var = 0, g_f4_flag = 5, g_f4_skiptaa = 1;
    g_f4c.calls = 100, g_f4_last_skip = 100;
    CHECK(!f4_handoff(f4_selected_mode()) && g_f4_skiptaa == 1); /* nothing to do */
    ab_compare_press(g_ab, true, 0, g_now);
    int frames = 0;
    while (f4_handoff(f4_selected_mode()) && g_f4_flag == 5)
    {
        CHECK(g_f4_skiptaa == 0); /* TAA runs again */
        g_f4c.calls++, g_now += 16 * MS;
        CHECK(++frames < 20);
    }
    CHECK(g_f4_flag == 0 && frames == 9);
    CHECK(!f4_handoff(f4_selected_mode()));
    /* and back: at once */
    ab_compare_end(g_ab);
    f4_handoff(f4_selected_mode());
    CHECK(g_f4_flag == 5);
    CHECK(!f4_handoff(f4_selected_mode()) && g_f4_skiptaa == 1);
    /* the game drew nothing meanwhile: a second at the most */
    g_f4_last_skip = g_f4c.calls;
    ab_compare_press(g_ab, true, 0, g_now);
    f4_handoff(f4_selected_mode());
    CHECK(g_f4_flag == 5);
    g_now += S;
    f4_handoff(f4_selected_mode());
    CHECK(g_f4_flag == 0);
    ab_compare_end(g_ab);
}

/* ---- D. the Upscaler row settles ---- */
static void test_press()
{
    const uint64_t t = 10 * S;
    CHECK(!ab_press_waits(0, t, AB_PRESS_NS)); /* no press */
    CHECK(ab_press_waits(t, t, AB_PRESS_NS));
    CHECK(ab_press_waits(t, t + 600 * MS - 1, AB_PRESS_NS));
    CHECK(!ab_press_waits(t, t + 600 * MS, AB_PRESS_NS));
    /* through five values 0.3 s apart: only the last one goes, 0.6 s after it */
    uint64_t press = 0, wrote_at = 0;
    int value = 0, wrote = 0, writes = 0;
    for (uint64_t now = t; now < t + 5 * S; now += 10 * MS)
    {
        const uint64_t d = now - t;
        if (d % (300 * MS) == 0 && d < 1500 * MS)
            press = now, value++;
        if (press && !ab_press_waits(press, now, AB_PRESS_NS))
            press = 0, wrote = value, writes++, wrote_at = now;
    }
    CHECK(writes == 1 && wrote == 5 && wrote_at == t + 1200 * MS + 600 * MS);
    /* the clock back: a little is "just now", far does not hold the pick for ever */
    CHECK(ab_press_waits(t, t - 100, AB_PRESS_NS));
    CHECK(!ab_press_waits(t, 1, AB_PRESS_NS));
}

/* ---- C. one reset ---- */
static void one_reset_start(std::set<std::string> sw, uint32_t applied)
{
    g_sw = sw;
    g_ul_applied = applied, g_ul_one_reset = {};
    g_f4q_gate = F4Q_G_IDLE, g_f4q_step_r = -1, g_f4q_4k_go = 0;
    g_ul_out_ok = true, g_ul_out_can = 1;
    g_ul_boot_s90 = 0x3f2aaaabu, g_ul_boot_s94 = UL_POST_1440;
}
static void test_one_reset()
{
    const std::set<std::string> k4 = {UL_FLAG_TAA, HXK_HYBRID_FLAG, UL_FLAG_720, UL_FLAG_OUT4K};
    /* the gate opens after a second: one mode change, not two */
    one_reset_start(k4, UL_KEEP);
    const uint64_t t = g_now;
    CHECK(ul_switch_mode() == UL_KEEP);
    g_now = t + 500 * MS;
    CHECK(ul_switch_mode() == UL_KEEP);
    g_f4q_gate = F4Q_G_OPEN; /* open, a store still draining: waits on */
    g_now = t + 1000 * MS;
    CHECK(ul_switch_mode() == UL_KEEP);
    g_f4q_4k_go = 1;
    CHECK(ul_switch_mode() == (UL_720 | UL_OUT4K) && !g_ul_one_reset.run);
    /* the gate never opens: the render goes in after 2 s, and stays in */
    one_reset_start(k4, UL_KEEP);
    const uint64_t u = g_now;
    CHECK(ul_switch_mode() == UL_KEEP);
    g_now = u + 2 * S - 1;
    CHECK(ul_switch_mode() == UL_KEEP);
    g_now = u + 2 * S;
    CHECK(ul_switch_mode() == UL_720);
    g_now = u + 2500 * MS;
    CHECK(ul_switch_mode() == UL_720); /* no second wait before it is applied */
    g_ul_applied = UL_720;
    CHECK(ul_switch_mode() == UL_720);
    /* the gate takes the render step, or the kernel is short: at once */
    for (int gate : {(int)F4Q_G_STEP1, (int)F4Q_G_WAITK})
    {
        one_reset_start(k4, UL_KEEP);
        CHECK(ul_switch_mode() == UL_KEEP);
        g_f4q_gate = gate;
        CHECK(ul_switch_mode() == UL_720);
    }
    one_reset_start({UL_FLAG_TAA, UL_FLAG_OUT4K}, UL_KEEP);
    g_f4q_step_r = UL_1080;
    CHECK(ul_switch_mode() == UL_1080);
    /* Output 1440P picked: nothing to wait for, also in the middle of a wait */
    one_reset_start(k4, UL_KEEP);
    CHECK(ul_switch_mode() == UL_KEEP);
    g_sw.erase(UL_FLAG_OUT4K);
    CHECK(ul_switch_mode() == UL_720 && !g_ul_one_reset.run);
    /* no live output this launch: 4K is not coming */
    one_reset_start(k4, UL_KEEP);
    g_ul_out_can = 0;
    CHECK(ul_switch_mode() == UL_720);
    /* what runs is what is wanted now: no wait is counted */
    one_reset_start({UL_FLAG_TAA, UL_FLAG_OUT4K}, UL_KEEP);
    CHECK(ul_switch_mode() == UL_KEEP && !g_ul_one_reset.run);
    /* already at 4K: a render change goes at once */
    one_reset_start({UL_FLAG_TAA, UL_FLAG_1080, UL_FLAG_OUT4K}, UL_720 | UL_OUT4K);
    g_f4q_4k_go = 1, g_f4q_gate = F4Q_G_OPEN;
    CHECK(ul_switch_mode() == (UL_1080 | UL_OUT4K));
}

int main()
{
    test_hold();
    test_fg_waits();
    test_compare();
    test_override();
    test_press();
    test_one_reset();
    printf("ab_compare: %d checks passed\n", g_checks);
    return 0;
}
