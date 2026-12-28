// SPDX-License-Identifier: GPL-3.0-only
/* Host test of the fast switching between the upscalers (v1.4.3b, R1 to ROCKSTAR NATIVE v1.4.3c) (run_ab_compare_test.sh): the rules of fsr4/ab_compare.h, then the console code
 * that uses them, cut out of the sources: ul_switch_mode (upscale_live.inc), and f4_selected_mode, f4_handoff,
 * f4_hold_fg_waits (fsr4_f4.inc); and R1's whole way to ROCKSTAR NATIVE and back - the pad's block, menu_compare_*
 * (menu.inc), f4_compare_tick, f4q_poll (fsr4_f4.inc) and ul_poll with the slot-10 hook (upscale_live.inc) - against a
 * game that resets when asked. The clock is in ns. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <functional>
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
    uint64_t calls, last_seq;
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
static void menu_compare_poll();
enum
{
    F4P_NONE,
    F4P_BUILDING,
    F4P_READY,
    F4P_DRAINING
};
static struct
{
    int phase;
    void *pool, *va;
    uint64_t pool_bytes;
    bool deferred;
    uint64_t drain_calls;
} g_f4;
static int g_f4_inflight;
static uint32_t *g_label, test_marker;
static uint32_t *f4_marker() { return &test_marker; }
static void ps5vk_flush_cpu_cache(const void *,int) {}
static unsigned drain_logs;
template <class... A> static void flog(const char *, const char *fmt, A...) {
    if (strstr(fmt,"waiting for GPU retirement after")) ++drain_logs;
}
#include "mode.inc"

/* the console's side of R1's way (E): the game's bytes, the menu's values, what ul_poll and f4q_poll call besides */
#define UL_LOG ""
template <class... A> static void F4L(const char *, A...) {}
#define UL_FLAG_NOHAZEFIX "nohaze"
#define F4R_RESET_FLAG "f4r-reset"
#define UL_POST_4K 0x3f800000u
#define UL_MAX_TRIES 3
#define UL_SLOW_TRIES 12
#define UL_SLOW_NS 5000000000ull
#define F4Q_RESET_NEED (64ull << 20)
#define F4Q_DIRECT_NEED (128ull << 20)
#define F4Q_STEP_NS 40000000000ull
#define G6_MVVIEW 1
#define G6_FSR4_LSFG 1
enum
{
    F4N_Y_NO,
    F4N_Y_CAN,
    F4N_Y_STOPPING,
    F4N_Y_WAITK,
    F4N_Y_DONE,
    F4N_Y_BOTH
};
enum
{
    IT_UPSCALER,
    IT_RENDER,
    IT_OUTPUT,
    IT_GEN,
    IT_PRESET,
    IT_N
};
enum
{
    UPS_OFF,
    UPS_TAA,
    UPS_K_HYBRID,
    UPS_PSSR
};
#define MENU_UPS_LIVE(v) ((v) == UPS_TAA || (v) == UPS_K_HYBRID)
#define MB_R1 1u
#define MB_L1 2u
#define MB_TOUCHPAD 4u
#define MB_L3 8u
#define MB_R3 16u
#define MB_CROSS 32u
static uint8_t g_pending = 0, g_in_reset = 0, g_up = 1;
static uint32_t g_kind = 6, g_sizes[2] = {};
static uint64_t g_active = 0;
#define MV_OBJ_FALLBACK 0ull
#define MV_ACTIVE_ADDR (&g_active)
#define UL_RESET_PENDING (&g_pending)
#define UL_IN_RESET (&g_in_reset)
#define UL_RENDERER_UP (&g_up)
#define UL_KIND_NOW (&g_kind)
#define UL_G_RENDER ((uint64_t)(uintptr_t)g_sizes)
#define UL_G_POST ((uint64_t)(uintptr_t)g_sizes)
static void (*g_slot10)(uint64_t) = nullptr; /* the game's slot 10: ours, or its own (null here) */
static void orig10(uint64_t) {}
static uint64_t g_ul_orig10 = (uint64_t)(uintptr_t)&orig10;
static bool ul_vt_write(uint64_t, uint64_t ptr)
{
    g_slot10 = ptr == g_ul_orig10 ? nullptr : (void (*)(uint64_t))(uintptr_t)ptr;
    return true;
}
struct ul_sizes
{
    uint32_t rw, rh, pw, ph, tw, th, s90, s94;
    uint64_t call;
};
static ul_sizes g_ul_cur = {};
static bool g_ul_hz_off, g_ul_ready, g_ul_on, g_ul_stuck, g_ul_removing, g_ul_req_open, g_f4q_step_fail, g_f4q_up_seen;
static int g_ul_tries, g_f4n_yield = F4N_Y_BOTH, g_render_size = 2, g_out_pick = 1;
static uint32_t g_ul_mode, g_ul_resets_done, g_ul_s10_last[3], g_ul_prev_s90, g_ul_prev_s94, g_ul_render_switches,
    g_ul_same_resets, g_ul_resets_seen, g_f4q_kfree_mib;
static uint64_t g_ul_s10_calls, g_ul_s10_reset_calls, g_ul_req_s10, g_ul_latches, g_ul_resets_req, g_ul_req_tsc,
    g_ul_next_try, g_ul_changes, g_ul_logged, g_ul_seq, g_ul_size_cuts, g_kernel;
[[maybe_unused]] static uint64_t g_ul_applies, g_ul_reset_applies, g_ul_flips, g_ul_reset_flips; /* v1.4.3e */
static constexpr uint64_t UL_RESET_FLIPS = 60;
static void sw_set(const char *n, bool on) { on ? (void)g_sw.insert(n) : (void)g_sw.erase(n); }
static const char *ul_name(uint32_t) { return ""; }
static bool mv_plausible(uint64_t p) { return p != 0; }
static uint32_t ul_ld32(uint64_t p, uint64_t off) { return p ? *(const uint32_t *)(uintptr_t)(p + off) : 0u; }
static void ul_haze_log() {}
static void ul_fx_say() {}
static int ul_fx_check(bool) { return 0; }
static void ul_fxo_check() {}
static void ul_fxo_reset_due(const char *) {}
static bool ul_fxo_reset_ok() { return true; }
enum { FXO_HELD = 1 };
static struct { int state; bool back_failed, back_wanted, back_done; uint64_t back_asked; const char *back_why; } g_fxo;
static void ul_fxo_restore_now(const char *) { g_fxo.state = 0; }
static void f4fg_live_poll() {}
static void f4q_shape_poll() {}
static void f4q_reset_hold();
static bool f4fg_draining(int) { return false; }
static bool g_f4fg_asked;
#define G6_FSR3 1
#define F4S_FLAG_MS "measure3"
#define F4S_FSR3_FLAG "fsr3"
#define F4T_FLAG_OFF "disabled"
#define F4T_FLAG_MS "measure"
#define F4T_LSFG_FLAG "lsfg"
static int f4t_v2 = -1;
static bool f4t_ms_asked() { return false; }
static bool f4t_ms_on() { return false; }
static bool f4t_on_switch() { return true; }
static struct { bool started, ms, want0, gate_gave_up; int build; } g_f4s, g_f4t;
static bool f4fg_build_window();
static uint64_t g_ul_frame_size;
static uint32_t g_f4q_fg_hold;
static bool g_menu_admitting;
static void menu_output_failed() { g_f4q_step_fail = true; g_out_pick = 0; }
static uint64_t f4q_kfree() { return g_kernel; }
/* the menu */
static int g_ival[IT_N], g_menu_page = 4;
static bool g_menu_open = true, g_f4k_run = false;
static uint32_t g_menu_values = 0, g_menu_values_applied = 0;
static uint64_t g_ups_press_t = 0, g_menu_pick_t = 0;
static void mpad_lock() {}
static void mpad_unlock() {}
static bool f4k_busy() { return g_f4k_run; }
static bool menu_ul_ready() { return g_ul_ready; }
static bool menu_upscaler_stuck() { return g_ul_stuck; }
static void menu_refresh() {}
static uint64_t g_flip_seq, g_present_done, g_fjobs_taken, g_fjobs_pushed, g_inline_submitted, g_reset_real_flips;
static uint64_t reached;
static constexpr unsigned g_gens=1, f5_cap=1;
enum { SLOT_READY=1, SLOT_CALLED, SLOT_MISSED };
static struct { int state; uint64_t seq; unsigned gens; } g_slots[3];
enum { ES_NONE, ES_READY, ES_TAKEN };
static struct { int state; } g_es_slots[2];
static bool g_stopped, es_block, es_idle=true, es_gpu=true, lsfg_gpu=true;
static void es_live_stop() { es_block=true; }
static void f4fg_resume_es() { es_block=false; }
static bool f4fg_tearing_down() { return false; }
static bool es_live_idle() { return es_idle; }
static bool es_live_gpu_done() { return es_gpu; }
static struct { uint64_t used[2]; } g_f4o={{~0ull,~0ull}};
static bool f4o_gpu_done(int i) { return i==1 && lsfg_gpu; }
static bool f4fg_lsfg_done(uint64_t);
static bool marker_reached(uint64_t seq) { return reached>=seq; }
struct reg_shared { uint64_t magic,expanded,expand_count,game_bufs[2],our_start,last[5]; };
static reg_shared reg={1,1,1,{100,200},2,{3}};
#define REG_STRUCT_ADDR (&reg)
#define REG_MAGIC_MIRROR 1
#define VK_NULL_HANDLE nullptr
struct VmaDetailedStatistics { struct { unsigned allocationCount; } statistics; };
static void vmaCalculatePoolStatistics(void*,void*,VmaDetailedStatistics*) {}
static void vmaDestroyPool(void*,void*) {}
static int reclaims;
static size_t lsfg_heap_reclaim() { CHECK(!g_ul_req_open); ++reclaims; return 1; }
static void f4_kernel_free(uint64_t*,uint64_t*) {}
#include "reset.inc"
#include "native.inc"
#include "pad.inc"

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

    CHECK(AB_COMPARE_NS == 120 * S);
    ab_compare c = {};
    const uint64_t t = 50 * S;
    CHECK(ab_compare_press(c, false, t) == AB_CMP_REFUSED && !ab_compare_on(c));
    CHECK(!ab_compare_over(c, true, 0, AB_COMPARE_NS)); /* off: nothing to end */
    CHECK(ab_compare_press(c, true, t) == AB_CMP_ON && ab_compare_on(c));
    CHECK(!ab_compare_over(c, false, t, AB_COMPARE_NS));
    CHECK(!ab_compare_over(c, false, t + 120 * S - 1, AB_COMPARE_NS));
    CHECK(ab_compare_over(c, false, t + 120 * S, AB_COMPARE_NS));
    CHECK(!ab_compare_over(c, false, t - 10, AB_COMPARE_NS)); /* another core's clock */
    CHECK(ab_compare_over(c, true, t, AB_COMPARE_NS));        /* stuck */
    /* off again, also when nothing is ready any more */
    CHECK(ab_compare_press(c, false, t + S) == AB_CMP_OFF && !ab_compare_on(c));
}

static void test_override()
{
    /* every pick, compared: no model shows, the pick and the switches stay */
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
        CHECK(ab_compare_press(g_ab, true, g_now) == AB_CMP_ON);
        CHECK(f4_selected_mode() == 0 && f4_picked_mode() == p.mode && g_sw == p.sw);
        ab_compare_end(g_ab);
        CHECK(f4_selected_mode() == p.mode);
    }

    /* the way to GAME TAA: with SKIP its history is old, so it runs beside the model first, for more than 8 calls */
    g_sw = {UL_FLAG_TAA, HXK_HYBRID_FLAG};
    g_f4_live_var = 0, g_f4_flag = 5, g_f4_skiptaa = 1;
    g_f4c.calls = 100, g_f4_last_skip = 100;
    CHECK(!f4_handoff(f4_selected_mode()) && g_f4_skiptaa == 1); /* nothing to do */
    ab_compare_press(g_ab, true, g_now);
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
    ab_compare_press(g_ab, true, g_now);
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

/* ---- E. R1: ROCKSTAR NATIVE and back, the console's code against a game that resets when asked ---- */
struct w_game
{
    int resets = 0, inserted = 0;
    bool broken = false; /* its resets do not call slot 10 */
    bool freezes = false; /* its next reset runs, and no frame comes after it (pid 450, reset #8) */
    bool frozen = false;
    bool no_upscaler = false; /* a screen that never calls it */
    bool gpu_stuck = false; /* the chain's last block never ends */
    int with_chain = 0;     /* resets that ran with a chain still loaded */
    uint64_t reset_at = 0;
    uint32_t s90 = 0x3f2aaaabu, s94 = 0x3f2aaaabu; /* the scales its images are made with */
};
static w_game g_game;
static struct
{
    int polls = 0, writes = 0;
    uint64_t drain_t0 = 0;
    uint64_t next_poll = 0, hook_out_at = 0;
} g_worker;
static std::set<std::string> g_pick_sw; /* what the menu's worker writes for the values picked */

static void game_reset()
{
    if (g_f4.phase != F4P_NONE)
        g_game.with_chain++;
    g_game.frozen = g_game.freezes, g_game.freezes = false;
    uint32_t self[64] = {};
    self[0x90 / 4] = g_ul_boot_s90, self[0x94 / 4] = g_ul_boot_s94;
    g_in_reset = 1;
    if (g_slot10 && !g_game.broken)
        g_slot10((uint64_t)(uintptr_t)self);
    g_in_reset = 0, g_pending = 0;
    if (!g_game.broken) /* else its images stay as they are */
        g_game.s90 = self[0x90 / 4], g_game.s94 = self[0x94 / 4];
    const uint64_t h = g_game.s90 == UL_RENDER_BITS[UL_720] ? 720 : g_game.s90 == UL_RENDER_BITS[UL_1080] ? 1080 : 1440;
    g_ul_frame_size = (h*16/9 << 48) | (h << 32) | (2560u << 16) | 1440u;
    g_game.resets++;
}
/* f4_tick, in short: the model's chain is there with the hook in, at its own sizes, and takes 200 ms to go back */
static void f4_tick_short(bool have)
{
    const bool out4k = sw_on(HXK_HYBRID_FLAG);
    bool want = !have || (g_ul_on && g_game.s90 == UL_RENDER_BITS[sw_on(UL_FLAG_1080) ? UL_1080 : UL_720] &&
                          g_game.s94 == (out4k ? UL_POST_4K : UL_POST_1440));
    if (!g_f4_reset_pending)
        g_f4_rdrain_t0 = 0;
    else if (!f4_taa_warming())
        want = false;
    if (g_f4.phase == F4P_NONE)
    {
        if (want && have && g_f4_flag >= 4 && !ul_reset_open() && !g_f4_reset_pending)
            g_f4.phase = F4P_READY;
    }
    else if (g_f4.phase == F4P_READY && !want)
        g_f4.phase = F4P_DRAINING, g_worker.drain_t0 = g_now;
    else if (g_f4.phase == F4P_DRAINING && !g_game.gpu_stuck && g_now - g_worker.drain_t0 > 200 * MS)
        g_f4.phase = F4P_NONE;
    g_f4_live_var = g_f4.phase == F4P_READY && g_f4_flag >= 4 && g_ul_on ? 0 : -1;
}
static void worker_poll()
{
    g_worker.next_poll = g_now + 500 * MS, g_worker.polls++;
    menu_compare_poll();
    if (g_menu_values != g_menu_values_applied &&
        !ab_press_waits(g_ups_press_t, g_now, AB_PRESS_NS)) /* menu_poll */
    {
        g_ups_press_t = 0, g_menu_values_applied = g_menu_values;
        g_sw = g_pick_sw, g_worker.writes++;
        menu_compare_picked(__atomic_exchange_n(&g_ab_pick, false, __ATOMIC_ACQ_REL));
    }
    ul_poll();
    f4_handoff(f4_selected_mode());
    f4q_poll();
}
/* one game frame, then the worker's work after it (loop_label_inline.inc frame_worker) */
static void frame()
{
    g_now += 16 * MS;
    ul_reset_fallback();
    if (g_game.frozen) /* no flip, no upscaler call: the worker's loop alone, a poll once nothing came for a second */
    {
        f4_tick_short(false);
        if (g_now >= g_worker.next_poll + S)
            worker_poll();
        return;
    }
    g_present_done=++g_flip_seq;
    if (!effective_gens()) ++g_reset_real_flips;
    g_ul_flips++;
    if (!g_game.no_upscaler)
        g_f4c.calls++, g_ul_applies++;
    f4_tick_short(true);
    if (g_f4_live_var >= 0)
    {
        g_game.inserted++;
        if (g_f4_skiptaa)
            g_f4_last_skip = g_f4c.calls;
    }
    if (!g_game.no_upscaler) ul_reset_boundary();
    if (g_pending && !g_game.reset_at)
        g_game.reset_at = g_now + 100 * MS;
    if (g_game.reset_at && g_now >= g_game.reset_at)
        game_reset(), g_game.reset_at = 0;
    if (f4_compare_tick())
        g_worker.next_poll = g_now;
    if (g_now < g_worker.next_poll)
        return;
    worker_poll();
}
static void run_for(uint64_t ns)
{
    for (const uint64_t end = g_now + ns; g_now < end;)
        frame();
}
static bool run_until(const std::function<bool()> &ok, uint64_t ns)
{
    for (const uint64_t end = g_now + ns; g_now < end;)
        if (frame(), ok())
            return true;
    return false;
}
static bool at_native()
{
    return !g_ul_on && !g_slot10 && g_game.s90 == g_ul_boot_s90 && g_game.s94 == g_ul_boot_s94 && !g_pending;
}
static bool at_hybrid4k()
{
    return g_ul_on && g_ul_applied == (UL_720 | UL_OUT4K) && g_game.s94 == UL_POST_4K && g_f4_live_var == 0 &&
           g_f4_flag == 5 && !ul_reset_open();
}
static void press(uint32_t b, uint32_t held = 0) { pad_r1(b, b | held, g_now); }
static void pick(int id, std::set<std::string> sw)
{
    if (id == IT_UPSCALER)
        g_ups_press_t = g_now;
    g_pick_sw = sw;
    pad_pick(id, g_ival[IT_UPSCALER], g_render_size, g_out_pick);
    g_menu_values++;
}
static const std::set<std::string> K4 = {UL_FLAG_TAA, HXK_HYBRID_FLAG, UL_FLAG_720, UL_FLAG_OUT4K};
static void world(std::set<std::string> sw, int ups)
{
    one_reset_start(sw, UL_KEEP);
    g_pick_sw = sw;
    ab_compare_end(g_ab);
    g_ab_pick = false;
    g_ab_note = AB_NOTE_NONE;
    g_ab_refused = AB_NO_NONE;
    g_ival[IT_UPSCALER] = ups;
    g_menu_values = g_menu_values_applied = 0, g_ups_press_t = 0;
    g_ul_ready = true, g_ul_on = g_ul_stuck = g_ul_removing = g_ul_req_open = false;
    g_ul_mode = UL_KEEP, g_ul_tries = 0, g_slot10 = nullptr;
    g_ul_reset_arm = 0;
    g_pending = g_in_reset = 0;
    g_f4_live_var = -1, g_f4_flag = 0, g_f4_skiptaa = 0, g_f4.phase = F4P_NONE;
    g_f4q_step_fail = false, g_f4fg_on = 1, g_kernel = 400 * MIB, g_f4k_run = false;
    g_game = {}, g_menu_open = true, g_menu_page = 4;
    run_for(3 * S);
}
static void test_native()
{
    /* K HYBRID 720p -> 4K, frame generation on: there in one reset, the hook out, everything else as it was */
    world(K4, UPS_K_HYBRID);
    CHECK(run_until(at_hybrid4k, 10 * S) && g_game.resets == 1);
    run_for(2 * S);
    const auto to_native = [] {
        g_game.resets = 0;
        press(MB_R1);
        CHECK(ab_compare_on(g_ab) && g_ab_note == AB_NOTE_ON);
        const uint64_t t = g_now;
        CHECK(run_until(at_native, 5 * S) && g_game.resets == 1);
        CHECK(g_now - t < 1500 * MS); /* at the press and once TAA is warm, not two polls later */
        CHECK(g_sw == K4 && g_ival[IT_UPSCALER] == UPS_K_HYBRID && g_worker.writes == 0);
    };
    to_native();
    /* its own reset and the menu closed do not end it: 100 s of the whole screen */
    g_menu_open = false, g_menu_page = 0;
    run_for(100 * S);
    CHECK(ab_compare_on(g_ab) && at_native() && g_game.resets == 1 && g_f4q_gate == F4Q_G_IDLE);
    /* R1 only on the Upscaling page, and never inside the shortcut */
    g_menu_open = true;
    press(MB_R1);
    CHECK(ab_compare_on(g_ab));
    g_menu_page = 4;
    for (uint32_t chord : {MB_L1, MB_TOUCHPAD, MB_L3, MB_R3})
    {
        press(MB_R1, chord);
        CHECK(ab_compare_on(g_ab));
    }
    /* R1: back in one reset, to the same switches */
    g_game.resets = 0;
    press(MB_R1);
    CHECK(!ab_compare_on(g_ab) && g_ab_note == AB_NOTE_OFF);
    CHECK(run_until(at_hybrid4k, 5 * S) && g_game.resets == 1);
    run_for(5 * S);
    CHECK(g_game.resets == 1 && at_hybrid4k() && g_sw == K4 && g_worker.writes == 0);

    /* 120 s: back by itself, from a closed menu */
    to_native();
    g_menu_open = false;
    g_game.resets = 0;
    const uint64_t t0 = g_ab.t0;
    CHECK(run_until([] { return !ab_compare_on(g_ab); }, 200 * S));
    CHECK(g_now - t0 >= 120 * S && g_now - t0 < 121 * S && g_ab_note == AB_NOTE_OFF);
    CHECK(run_until(at_hybrid4k, 5 * S) && g_game.resets == 1);
    g_menu_open = true;

    /* R1 twice, faster than the reset: the same mode, no 1440p in between */
    run_for(S);
    for (uint64_t gap : {16 * MS, 200 * MS, 260 * MS, 300 * MS})
    {
        g_game.resets = 0;
        press(MB_R1);
        run_for(gap);
        press(MB_R1);
        CHECK(!ab_compare_on(g_ab));
        run_for(4 * S);
        CHECK(at_hybrid4k() && g_game.resets <= 2 && g_sw == K4);
    }

    /* a generator or any other row changed meanwhile: it goes on. The Upscaler, Render, Output rows end it, in the poll
     * that writes them: not a reset for the old pick */
    to_native();
    pick(IT_GEN, K4);
    run_for(2 * S);
    CHECK(ab_compare_on(g_ab) && at_native() && g_worker.writes == 1);
    g_game.resets = 0;
    pick(IT_UPSCALER, {UL_FLAG_720, UL_FLAG_OUT4K}); /* ROCKSTAR NATIVE itself */
    g_ival[IT_UPSCALER] = UPS_OFF;
    run_for(300 * MS);
    CHECK(ab_compare_on(g_ab)); /* the row is still settling */
    press(MB_R1);
    CHECK(ab_compare_on(g_ab)); /* nor does R1 send it to the old pick now */
    run_for(4 * S);
    CHECK(!ab_compare_on(g_ab) && g_ab_note == AB_NOTE_PICK && g_game.resets == 0 && at_native());
    /* and there R1 has nothing to compare */
    press(MB_R1);
    CHECK(!ab_compare_on(g_ab) && g_ab_refused == AB_NO_NATIVE);
    pad_r1(MB_CROSS, MB_CROSS, g_now);
    CHECK(g_ab_refused == AB_NO_NONE);
    for (int id : {(int)IT_RENDER, (int)IT_OUTPUT})
    {
        world(K4, UPS_K_HYBRID);
        CHECK(run_until(at_hybrid4k, 10 * S));
        run_for(S);
        g_worker.writes = 0;
        to_native();
        g_game.resets = 0;
        pick(id, {UL_FLAG_TAA, HXK_HYBRID_FLAG, UL_FLAG_720});
        run_for(5 * S);
        CHECK(!ab_compare_on(g_ab) && g_ul_applied == UL_720 && g_game.resets == 1);
        g_worker.writes = 0;
    }

    /* a preset that changes them ends it too, one that does not goes on */
    ab_compare_end(g_ab);
    g_ab_pick = false;
    ab_compare_press(g_ab, true, g_now);
    pad_pick(IT_PRESET, g_ival[IT_UPSCALER], g_render_size, g_out_pick);
    CHECK(!g_ab_pick);
    pad_pick(IT_PRESET, g_ival[IT_UPSCALER], g_render_size + 1, g_out_pick);
    CHECK(g_ab_pick);

    /* the game does not take native: stuck ends it, and the pick is what runs */
    world(K4, UPS_K_HYBRID);
    CHECK(run_until(at_hybrid4k, 10 * S));
    run_for(S);
    g_game.broken = true;
    press(MB_R1);
    CHECK(run_until([] { return !ab_compare_on(g_ab); }, 110 * S) && g_ab_note == AB_NOTE_STUCK);
    run_for(2 * S);
    CHECK(at_hybrid4k() && !g_ul_stuck && !g_ul_removing && g_sw == K4);

    /* GAME TAA at the launch's own sizes: only the hook goes out and in, no reset */
    world({UL_FLAG_TAA}, UPS_TAA);
    CHECK(g_ul_on && g_game.resets == 0);
    press(MB_R1);
    CHECK(run_until(at_native, S)); // hook removal now includes the real-only pre-hold
    CHECK(ab_compare_on(g_ab) && g_game.resets == 0);
    press(MB_R1);
    run_for(100 * MS);
    CHECK(g_ul_on && g_game.resets == 0);

    /* 1440p -> 4K picked by hand beside frame generation: coming back does not put Render at 1080P */
    world({UL_FLAG_TAA, UL_FLAG_1080, UL_FLAG_OUT4K}, UPS_TAA);
    CHECK(run_until([] { return g_ul_applied == (UL_1080 | UL_OUT4K); }, 10 * S));
    const std::set<std::string> own = {UL_FLAG_TAA, UL_FLAG_OUT4K};
    pick(IT_RENDER, own);
    CHECK(run_until([] { return g_ul_applied == UL_OUT4K && !ul_reset_open(); }, 10 * S) && g_sw == own);
    run_for(S);
    g_game.resets = 0;
    press(MB_R1);
    CHECK(run_until(at_native, 5 * S));
    run_for(5 * S);
    press(MB_R1);
    run_for(5 * S);
    CHECK(g_ul_applied == UL_OUT4K && g_sw == own && g_game.resets == 2);

    /* refused while anything is on its way */
    const std::function<void()> busy[] = {[] { g_ul_req_open = true; }, [] { g_pending = 1; }, [] { g_in_reset = 1; },
                                          [] { g_ups_press_t = g_now; }, [] { g_menu_values++; },
                                          [] { g_ul_ready = false; }, [] { g_ul_mode = UL_1080; }, [] { g_f4k_run = true; },
                                          [] { g_ival[IT_UPSCALER] = UPS_PSSR; }};
    for (const auto &b : busy)
    {
        world({UL_FLAG_TAA}, UPS_TAA);
        CHECK(menu_compare_blocked() == AB_NO_NONE);
        b();
        press(MB_R1);
        CHECK(!ab_compare_on(g_ab) && g_ab_refused == AB_NO_BUSY);
    }
}

/* ---- F. v1.4.3e: the crash of pid 450 (R1 from HELIXSR K 720p -> 1440p, reset #8) ---- */
static const std::set<std::string> K1440 = {UL_FLAG_TAA, HXK_BYOF_FLAG, UL_FLAG_720};
static bool at_k(uint32_t mode, int flag)
{
    return g_ul_on && g_ul_applied == mode && g_f4_live_var == 0 && g_f4_flag == flag && !ul_reset_open();
}
static void test_reset_order()
{
    const struct
    {
        std::set<std::string> sw;
        uint32_t mode;
        int flag;
    } picks[] = {{K1440, UL_720, 4}, {K4, UL_720 | UL_OUT4K, 5},
                 {{UL_FLAG_TAA, HXK_BYOF_FLAG, UL_FLAG_1080}, UL_1080, 4},
                 {{UL_FLAG_TAA, HXK_HYBRID_FLAG, UL_FLAG_1080, UL_FLAG_OUT4K}, UL_1080 | UL_OUT4K, 5}};
    for (const auto &p : picks)
    {
        const auto up = [&] { return at_k(p.mode, p.flag); };
        /* the chain is gone before the game's reset, 20 times there and back */
        world(p.sw, UPS_K_HYBRID);
        CHECK(run_until(up, 10 * S));
        for (int i = 0; i < 20; i++)
        {
            run_for((uint64_t)(100 + 37 * i) * MS);
            g_game.resets = 0;
            press(MB_R1);
            CHECK(run_until(at_native, 5 * S) && g_game.resets == 1 && g_game.with_chain == 0);
            CHECK(g_f4.phase == F4P_NONE);
            press(MB_R1);
            CHECK(run_until(up, 5 * S) && g_game.resets == 2);
        }
        // Changing the input while at native exits comparison straight to the other K pack.
        run_for(S);
        press(MB_R1);
        CHECK(run_until(at_native, 5*S));
        auto other = p.sw;
        const bool was720 = other.erase(UL_FLAG_720) != 0;
        other.erase(UL_FLAG_1080);
        other.insert(was720 ? UL_FLAG_1080 : UL_FLAG_720);
        const uint32_t mode = (p.mode & UL_OUT4K) | (was720 ? UL_1080 : UL_720);
        g_game.resets = 0;
        pick(IT_RENDER, other);
        CHECK(run_until([&] { return at_k(mode, p.flag); }, 5*S));
        CHECK(!ab_compare_on(g_ab) && g_game.resets == 1);
        world(p.sw, UPS_K_HYBRID);
        CHECK(run_until(up, 10*S));
        /* the reset runs and no frame follows: the reset stays open and the hook in, for as long as that lasts */
        const uint32_t done = g_ul_resets_done;
        g_game.resets = 0, g_game.freezes = true;
        press(MB_R1);
        CHECK(run_until([] { return g_game.frozen; }, 5 * S));
        run_for(10 * S);
        CHECK(g_ul_applied == UL_KEEP && !g_pending && !g_in_reset); /* the game's side of it is over */
        CHECK(ul_reset_open() && g_ul_on && g_ul_resets_done == done && g_game.resets == 1);
        CHECK(menu_compare_blocked() == AB_NO_BUSY);
        /* the first frame at last: over, the hook out, no second reset */
        g_game.frozen = false;
        CHECK(run_until(at_native, S) && g_ul_resets_done == done + 1 && g_game.resets == 1);
        press(MB_R1);
        CHECK(run_until(up, 5 * S));
        /* a screen without the upscaler after the reset: its flips close it, about a second later */
        press(MB_R1);
        CHECK(run_until([] { return g_in_reset != 0 || g_pending != 0; }, 5 * S));
        g_game.no_upscaler = true;
        CHECK(run_until(at_native, 3 * S));
        g_game.no_upscaler = false;
        press(MB_R1);
        CHECK(run_until(up, 5 * S));
        /* R1 again while the chain drains: no reset at all, and the chain comes back */
        run_for(S);
        g_game.resets = 0;
        press(MB_R1);
        CHECK(run_until([] { return g_f4.phase == F4P_DRAINING; }, S));
        press(MB_R1);
        CHECK(run_until(up, 5 * S));
        run_for(3 * S);
        CHECK(up() && g_game.resets == 0);
        /* A submitted block stays protected after the 5 s warning, until retirement. */
        for (int i = 0; i < 2; i++)
        {
            g_game.gpu_stuck = true, g_game.resets = 0;
            press(MB_R1);
            run_for(4500 * MS);
            CHECK(g_game.resets == 0 && g_ul_on);
            run_for(3*S);
            CHECK(!g_game.resets && !ul_reset_open() && g_f4_rdrain_said);
            g_game.gpu_stuck = false;
            CHECK(run_until(at_native, 3 * S) && g_game.resets == 1);
            press(MB_R1);
            CHECK(run_until(up, 5 * S));
            run_for(S);
        }
    }
}

static void test_live_gate()
{
    g_f4.deferred = true;
    for (int gen = 0; gen < 4; ++gen)
    {
        world(K1440, UPS_K_HYBRID);
        auto hybrid = K4;
        if (gen == 1) hybrid.insert(F4S_FSR3_FLAG);
        if (gen == 2) hybrid.insert(F4T_LSFG_FLAG);
        f4t_v2 = gen == 3 ? 0 : -1;
        g_f4fg_live_state = F4FG_LIVE_OFF;
        g_f4fg_on = 0;
        CHECK(!f4fg_build_window());
        pick(IT_UPSCALER, hybrid);
        CHECK(run_until(at_hybrid4k, 8*S) && g_f4q_gate == F4Q_G_OPEN);
        CHECK(!f4s_holds_4k() && !f4t_holds_4k());
        press(MB_R1);
        CHECK(run_until(at_native, 5*S));
        press(MB_R1);
        CHECK(run_until(at_hybrid4k, 8*S));
        g_f4fg_live_state = F4FG_LIVE_ON;
        g_f4fg_on = 1;
        CHECK(f4fg_build_window());
        CHECK(f4s_holds_4k() == (gen == 1));
        CHECK(f4t_holds_4k() == (gen >= 2));
        g_f4s.started = g_f4t.started = true;
        g_f4s.build = g_f4t.build = 1;
        CHECK(!f4s_holds_4k() && !f4t_holds_4k());
        g_f4s = g_f4t = {};
        f4t_v2 = -1;
    }
    for (bool low : {true, false})
    {
        world({}, UPS_K_HYBRID);
        g_f4q_up_seen = false;
        g_kernel = 90*MIB;
        g_f4fg_on = 0;
        g_sw = K4;
        if (!low) g_sw.erase(UL_FLAG_720), g_sw.insert(UL_FLAG_1080);
        f4q_poll();
        f4q_poll();
        CHECK(g_f4q_gate == F4Q_G_STEP1 && g_f4q_step_r == (low ? UL_720 : UL_1080));
        if (low) {
            g_sw.erase(UL_FLAG_720); g_sw.insert(UL_FLAG_1080);
            g_now += 39*S;
            f4q_poll();
            CHECK(g_f4q_step_r == UL_1080);
            g_sw.erase(UL_FLAG_1080); g_sw.insert(UL_FLAG_720);
            g_now += 2*S;
            f4q_poll();
            CHECK(g_f4q_step_r == UL_720 && !g_f4q_step_fail);
        }
        CHECK(run_until([] { return g_f4q_gate == F4Q_G_OPEN; }, 6*S));
        CHECK(!g_f4q_step_fail && (g_ul_applied & 15) == (low ? UL_720 : UL_1080));
    }
}

static void test_safety()
{
    world(K1440, UPS_K_HYBRID);
    CHECK(at_k(UL_720, 4));
    g_game.resets = g_game.with_chain = 0;
    g_sw = K4;
    g_ul_out_ok = false;
    g_f4n_yield = F4N_Y_NO;
    CHECK(!f4q_4k_hold());
    g_f4n_yield = F4N_Y_CAN;
    CHECK(f4q_4k_hold());
    g_f4n_yield = F4N_Y_BOTH;
    g_ul_out_ok = true;
    CHECK(f4q_4k_hold());
    g_f4q_gate = F4Q_G_STEP1;
    g_f4q_step_r = UL_1080;
    g_ul_one_reset.run = true;
    g_sw = {UL_FLAG_TAA, HXK_BYOF_FLAG};
    CHECK(ul_switch_mode() == UL_KEEP); // stale staged render must not leak into the first 1440p poll
    g_sw = K1440;
    worker_poll();
    CHECK(!f4q_4k_hold() && !g_f4q_4k_go && g_f4q_gate == F4Q_G_IDLE && g_f4q_step_r == -1);
    CHECK(!g_ul_one_reset.run && !ul_reset_open());
    pick(IT_RENDER, {UL_FLAG_TAA, HXK_BYOF_FLAG, UL_FLAG_1080});
    CHECK(run_until([] { return g_ul_reset_arm == 1; }, 4*S));
    CHECK(g_f4.phase == F4P_NONE && !g_pending && ul_reset_open() && f4_apply_reset_busy());
    ul_poll();
    CHECK(ul_reset_open() && !g_pending);
    uint32_t self[64] = {};
    CHECK(g_slot10);
    g_slot10((uintptr_t)self);
    CHECK(g_pending && !g_ul_reset_arm);
    CHECK(run_until([] { return at_k(UL_1080, 4); }, 5*S));
    CHECK(g_game.resets == 1 && !g_game.with_chain);
    CHECK(!f4_apply_reset_busy());
    g_pending = 1;
    CHECK(f4_apply_reset_busy());
    g_pending = 0;
    g_in_reset = 1;
    CHECK(f4_apply_reset_busy());
    g_in_reset = 0;
    g_f4q_fg_hold = 8;
    g_sw.insert(F4R_RESET_FLAG);
    CHECK(run_until([] { return g_ul_reset_arm == 1; }, 4*S));
    CHECK(!g_pending && g_f4.phase == F4P_NONE && g_f4q_fg_hold == (9 | F4Q_HOLD_RESET_PRE));
    g_now += 499*MS;
    ul_reset_fallback();
    CHECK(!g_pending);
    g_now += MS;
    ul_reset_fallback();
    CHECK(g_pending && !g_ul_reset_arm);
    CHECK(run_until([] { return at_k(UL_1080, 4); }, 5*S));
    CHECK(g_game.resets == 2 && !g_game.with_chain && !sw_on(F4R_RESET_FLAG));
    ul_reset_boundary();
    CHECK(!g_pending);
    g_fxo.state = FXO_HELD;
    CHECK(!ul_fxo_restore_safe("test") && g_fxo.back_wanted);
    g_now += S-1;
    CHECK(!ul_fxo_restore_safe("test") && g_fxo.state == FXO_HELD);
    ++g_now;
    CHECK(ul_fxo_restore_safe("test") && !g_fxo.state);
    char buf[80];
    CHECK(std::string(f4o_settled_text(buf, ~0ull)) == "(Frame gen switched off, the row unchanged)");
    CHECK(std::string(f4o_settled_text(buf, 1500)) == "the Generator row left it 1.5 s ago");
}

static void test_drain_log()
{
    g_f4.phase=F4P_DRAINING;
    g_f4_rdrain_t0=0;
    drain_logs=0;
    CHECK(!f4_reset_drained());
    g_now+=5*S-1;
    CHECK(!f4_reset_drained() && !drain_logs);
    ++g_now;
    CHECK(!f4_reset_drained() && drain_logs==1);
    g_now+=25*S-1;
    CHECK(!f4_reset_drained() && drain_logs==1);
    ++g_now;
    CHECK(!f4_reset_drained() && drain_logs==2);
    g_now+=60*S;
    CHECK(!f4_reset_drained() && drain_logs==2);
}

static void test_fg_reset()
{
    world(K1440, UPS_K_HYBRID);
    g_sw={UL_FLAG_TAA,HXK_BYOF_FLAG,UL_FLAG_1080};
    g_f4q_fg_hold=0;
    g_f4.phase=F4P_DRAINING;
    g_slots[0]={SLOT_READY,6,1};
    g_slots[1]={SLOT_CALLED,4,1};
    g_slots[2]={SLOT_READY,5,0};
    g_fjobs_pushed=1;
    ul_poll();
    CHECK((g_f4q_fg_hold & F4Q_HOLD_RESET_PRE) && es_block && effective_gens()==0); // T2
    CHECK(g_slots[0].state==SLOT_MISSED && g_slots[2].state==SLOT_READY);
    CHECK(!g_ul_reset_arm && g_ul_mode==UL_720);
    g_f4.va=g_f4.pool=&reg;
    g_f4.pool_bytes=1024;
    g_f4.phase=F4P_NONE;
    f4_pool_release("chain freed");
    CHECK(!g_f4.pool && reclaims==0 && g_reclaim_bytes==1024); // T5
    g_stopped=true;
    CHECK(!f4fg_reset_quiesced()); // stopped does not waive jobs or markers
    g_stopped=false;
    g_reset_real_flips+=2;
    ul_poll();
    CHECK(!g_ul_reset_arm);
    ++g_reset_real_flips;
    CHECK(!f4fg_reset_quiesced());
    reached=4;
    CHECK(!f4fg_reset_quiesced());
    g_fjobs_taken=1;
    g_present_done=g_flip_seq-2;
    CHECK(!f4fg_reset_quiesced());
    g_present_done=g_flip_seq;
    es_idle=false;
    CHECK(!f4fg_reset_quiesced());
    es_idle=true; lsfg_gpu=false;
    g_f4o.used[1]=4;
    CHECK(!f4fg_reset_quiesced());
    g_f4o.used[1]=6; // canceled READY, then reused before the poll
    g_slots[0]={0,9,0};
    g_slots[1]={0,10,0};
    g_inline_submitted=4;
    reached=3;
    CHECK(!f4fg_reset_quiesced());
    reached=4;
    CHECK(f4fg_reset_quiesced());
    g_f4o.used[1]=4;
    lsfg_gpu=true;
    g_now+=S; // TAA warm-up complete
    ul_poll();
    CHECK(g_ul_mode==UL_1080 && g_ul_reset_arm && reclaims==1); // T1
    ul_poll();
    CHECK(reclaims==1);
    // Force expiry before posting an arm. An arm or an open request must win even then.
    g_ul_reset_arm=0; g_ul_req_open=false; g_fg_admitting=false;
    f4q_reset_hold();
    g_now+=16*S; g_flip_seq+=90;
    g_ul_reset_arm=1;
    g_f4_reset_pending=false;
    g_flip_seq+=31;
    f4q_reset_hold();
    CHECK((g_f4q_fg_hold & F4Q_RESET_BITS)==F4Q_RESET_BITS); // T6
    g_ul_reset_arm=0; g_ul_req_open=true; g_flip_seq+=31;
    f4q_reset_hold();
    CHECK((g_f4q_fg_hold & F4Q_RESET_BITS)==F4Q_RESET_BITS);
    g_ul_req_open=false; g_pending=1; g_flip_seq+=31;
    f4q_reset_hold();
    CHECK((g_f4q_fg_hold & F4Q_RESET_BITS)==F4Q_RESET_BITS);
    g_pending=0; g_in_reset=1; g_flip_seq+=31;
    f4q_reset_hold();
    CHECK((g_f4q_fg_hold & F4Q_RESET_BITS)==F4Q_RESET_BITS);
    g_in_reset=0; g_ul_applied=g_ul_mode; g_fg_admitting=g_f4_reset_pending=false;
    f4q_reset_hold(); g_flip_seq+=30; f4q_reset_hold();
    CHECK(!es_block && !(g_f4q_fg_hold & F4Q_RESET_BITS));
    g_sw=K1440;
    ul_poll();
    g_now+=5*S; ul_poll();
    CHECK(g_pre_warned && !g_pre_timeout && !g_ul_reset_arm);
    g_now+=25*S; ul_poll();
    CHECK(g_pre_timeout && !g_f4_reset_pending && !g_ul_reset_arm);
    g_flip_seq+=30;
    f4q_reset_hold();
    CHECK(!es_block);
    // Registration fields can be reused by Custom radio. Buffer-only
    // writes are ignored. One same-handle registration belongs to 4K.
    g_f4fg_on=0;
    ++reg.game_bufs[0]; ul_videoout_poll();
    CHECK(!(g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT));
    g_ul_mode=g_ul_applied ^ UL_OUT4K;
    CHECK(ul_request_reset("output",true));
    ++reg.expand_count; ul_videoout_poll();
    CHECK(!(g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT));
    g_ul_reset_arm=0; g_ul_req_open=false;
    g_ul_mode=g_ul_applied;
    ++reg.expand_count;
    CHECK(!ul_request_reset("test",true) && (g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT)); // T7
    g_now+=2*S; ++reg.last[0]; ul_videoout_poll();
    g_now+=3*S-1;
    CHECK(!ul_request_reset("test",true));
    ++g_now;
    CHECK(ul_request_reset("test",true) && !(g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT));
    g_ul_reset_arm=0; g_ul_req_open=false;
    for (int i=0;i<6;++i) { ++reg.expand_count; ul_videoout_poll(); }
    CHECK(!(g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT));
    g_now+=31*S; ++reg.expand_count; ul_videoout_poll();
    CHECK(g_f4q_fg_hold & F4Q_HOLD_VIDEOOUT);
    g_now+=3*S; ul_videoout_poll();
}

static void test_abandoned_fg_reset()
{
    world({UL_FLAG_TAA}, UPS_TAA); // leave the previous fixture's stalled pick
    world(K1440, UPS_K_HYBRID);
    CHECK(at_k(UL_720,4));
    g_f4.phase=F4P_NONE; g_f4_live_var=-1;
    g_sw={UL_FLAG_TAA,HXK_BYOF_FLAG,UL_FLAG_1080};
    g_kind=5; g_stopped=true;
    ul_poll(); f4q_reset_hold();
    CHECK(g_fg_admitting && es_block && !g_ul_reset_arm);
    CHECK(f4fg_reset_quiesced()); // stopped and fully drained, no worker flips
    g_now+=16*S; ul_poll(); f4q_reset_hold();
    CHECK(!g_fg_admitting && !g_ul_reset_arm && g_ul_mode==g_ul_applied);
    g_stopped=false;
    auto verify_resume=[] {
        g_now+=16*S; g_present_done=(g_flip_seq+=31);
        ul_poll(); f4q_reset_hold();
        CHECK(!g_ul_reset_arm && !es_block && !(g_f4q_fg_hold & F4Q_RESET_BITS));
        CHECK(effective_gens()==1);
    };
    verify_resume();

    // A fresh pick after give-up must work, even within the release window.
    g_sw=K1440; ul_poll();
    g_sw={UL_FLAG_TAA,HXK_BYOF_FLAG,UL_FLAG_1080};
    ul_poll(); f4q_reset_hold();
    CHECK(!g_pre_timeout && g_fg_admitting && es_block);
    g_reset_real_flips+=3; ul_poll(); f4q_reset_hold();
    CHECK(g_ul_mode==UL_1080);
    g_ul_tries=UL_MAX_TRIES+UL_SLOW_TRIES;
    g_kind=6; ul_poll(); f4q_reset_hold();
    CHECK(!g_fg_admitting && g_ul_tries==UL_MAX_TRIES+UL_SLOW_TRIES+1);
    verify_resume();

    g_sw.clear(); ul_poll(); f4q_reset_hold();
    CHECK(g_ul_removing && es_block);
    g_kind=5; g_reset_real_flips+=3; ul_poll(); f4q_reset_hold();
    g_ul_tries=UL_MAX_TRIES+UL_SLOW_TRIES;
    ul_poll(); f4q_reset_hold();
    CHECK(g_ul_stuck && !g_fg_admitting);
    verify_resume();

    // Cancel before retirement, then drop PRE. The next ordinary poll
    // must account for the release once, even if no reset follows.
    g_kind=6; g_sw=K1440; ul_poll();
    g_sw={UL_FLAG_TAA,HXK_BYOF_FLAG,UL_FLAG_1080};
    ul_poll(); f4q_reset_hold();
    const int before=reclaims;
    g_f4.va=g_f4.pool=&reg; g_f4.pool_bytes=4096;
    f4_pool_release("cancel");
    CHECK(g_reclaim_bytes==4096 && reclaims==before);
    g_sw=K1440; ul_poll(); f4q_reset_hold();
    g_present_done=(g_flip_seq+=31); f4q_reset_hold();
    CHECK(!es_block && !g_fg_admitting);
    ul_poll(); ul_poll();
    CHECK(!g_reclaim_bytes && reclaims==before+1);
}

int main()
{
    test_hold();
    test_fg_waits();
    test_compare();
    test_override();
    test_press();
    test_one_reset();
    test_native();
    test_reset_order();
    test_live_gate();
    test_safety();
    test_drain_log();
    test_fg_reset();
    test_abandoned_fg_reset();
    printf("ab_compare: %d checks passed\n", g_checks);
    return 0;
}
