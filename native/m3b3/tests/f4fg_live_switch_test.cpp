// SPDX-License-Identifier: GPL-3.0-only
#include "../fsr4/f4fg_live.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

// Production preflight with verified synthetic packs. Count accesses to prove
// incompatible layouts refuse before opening a pack or retiring the old store.
static bool no4k, f4t_guard_blocked;
static int checks, g_f4_live_var = -1;
static unsigned g_ul_applied;
static uint64_t g_ul_frame_size;
enum { UL_OUT4K=16, F4_NVAR=1, F4T_FLAG_OFF=0, F4T_HOLD_BUDGET=0 };
static struct { unsigned oh; } f4_var_tab[]={{2160}};
static bool sw_on(int) { return false; }
static bool f4t_4k_asked() { return !no4k; }
static bool f4t_v2_verified() { ++checks; return true; }
static void lsfg_heap_hold(int,int) {}
namespace lsfg {
struct ShaderPack {
    bool verify() { ++checks; return true; }
    template<class F> bool stream(bool,size_t&,F) { return true; }
};
}
#include "preflight.inc"

int main()
{
    for (int target : {F5_ONE_LSFG, F5_ONE_LSFG4}) {
        no4k=true; checks=0; g_ul_frame_size=2160; // TAA at 4K without a neural variant
        assert(!f4t_preflight(target) && !checks);
        g_ul_frame_size=0; g_ul_applied=UL_OUT4K; // loading
        assert(!f4t_preflight(target) && !checks);
        g_ul_applied=0; g_ul_frame_size=1440;
        assert(f4t_preflight(target) && checks==1);
        no4k=false; g_ul_frame_size=2160;
        assert(f4t_preflight(target) && checks==2);
    }
    // Synthetic x2 stores at the exact admission boundary for 720p K Hybrid.
    constexpr uint64_t M = 1ull << 20, hybrid = 236*M, store = 128*M;
    const f5_pools pools{store, 0, 0, store};
    const int engines[] = {F5_ONE_MOTION, F5_ONE_FSR3, F5_ONE_LSFG, F5_ONE_LSFG4};
    for (int gen : engines) {
        uint64_t take = 0;
        bool passed = false;
        const auto sum = hybrid + store + F5_HEADROOM;
        const int tier = f5_tier_w(sum, hybrid, hybrid, 0, pools, {false,false,true}, gen, &passed, &take);
        assert(tier == (f5_is_lsfg(gen) ? F5_TIER_LSFG_4K : F5_TIER_BOTH));
        assert(take == hybrid && f5_tier_pool(tier,pools) == store);
        assert(!f5_fits_all(sum - 1, hybrid, hybrid, store));
        assert(!f5_fits_all(sum, hybrid - 1, hybrid, store));
    }
    f4fg_selection pick;
    int active = F5_ONE_MOTION;
    auto change = [&](int row) {
        int target = pick.target(row);
        assert(f4fg_next_state(true, active, target, false) == F4FG_LIVE_ON);
        assert(f4fg_next_state(true, active, target, true) == F4FG_LIVE_SWITCHING);
        assert(f4fg_draining(F4FG_LIVE_SWITCHING));
        // Pausing or exceeding the watchdog timeout never authorizes release.
        for (unsigned poll = 0; poll < 100; ++poll) {
            assert(!f4fg_cpu_idle(false, false, 0, true, true));
            assert(!f4fg_gpu_idle(false, true, false));
        }
        assert(!f4fg_cpu_idle(true, true, 0, true, true));
        assert(!f4fg_cpu_idle(true, false, 1, true, true));
        assert(!f4fg_cpu_idle(true, false, 0, false, true));
        assert(!f4fg_cpu_idle(true, false, 0, true, false));
        assert(f4fg_cpu_idle(true, false, 0, true, true));
        assert(!f4fg_gpu_idle(true, false, false));
        assert(f4fg_gpu_idle(false, false, true));
        assert(f4fg_gpu_idle(true, true, false));
        active = target;
        assert(f4fg_next_state(true, active, pick.target(row), true) == F4FG_LIVE_ON);
    };
    assert(f4fg_next_state(true, active, active, true) == F4FG_LIVE_ON);
    change(F5_ONE_LSFG);
    pick.reject(F5_ONE_LSFG4,active);
    assert(pick.target(F5_ONE_LSFG4)==F5_ONE_LSFG);
    pick.reset();
    change(F5_ONE_LSFG4);
    change(F5_ONE_LSFG);
    change(F5_ONE_LSFG4);
    change(F5_ONE_MOTION);
    change(F5_ONE_FSR3);
    // Missing or corrupt pack fails before drain. No retries on every poll.
    pick.reject(F5_ONE_LSFG, active);
    assert(pick.target(F5_ONE_LSFG) == active);
    assert(pick.target(F5_ONE_FSR3) == active);
    change(F5_ONE_LSFG);
    // Placement or compile failed after the old pool was retired.
    pick.reject(F5_ONE_LSFG, F5_ONE_FSR3);
    change(F5_ONE_LSFG);
    assert(active == F5_ONE_FSR3);
    pick.reset();
    assert(pick.target(F5_ONE_LSFG) == F5_ONE_LSFG);
    assert(f4fg_next_state(false, active, F5_ONE_LSFG, true) == F4FG_LIVE_STOPPING);
    assert(f4fg_draining(F4FG_LIVE_STOPPING) && !f4fg_draining(F4FG_LIVE_OFF));
    assert(f5_mode_asks_x3(true, false, false, false, true, false, F5_ONE_FSR3, false));
    assert(!f5_mode_asks_x3(true, false, false, false, true, false, F5_ONE_FSR3, true));
    assert(!f5_mode_asks_x3(true, false, false, false, true, false, F5_ONE_MOTION, false));
    puts("F4FG live switch PASS: retirement, quarantine, selection, fallback, x3");
}
