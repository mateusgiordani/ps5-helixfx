// SPDX-License-Identifier: GPL-3.0-only
#include "../fsr4/f4fg_live.h"
#include <cassert>
#include <cstdio>

int main()
{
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
