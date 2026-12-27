// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "f5_pick.h"

// Worker-owned. The active layout stays pinned until retirement. An unsuccessful
// selection is retried only after leaving its row or toggling FG off and on.
enum {
    F4FG_LIVE_OFF, F4FG_LIVE_ON, F4FG_LIVE_STOPPING, F4FG_LIVE_SWITCHING
};

struct f4fg_selection {
    int rejected = -1;
    int fallback = F5_ONE_MOTION;

    int target(int request)
    {
        if (request != rejected) rejected = -1;
        return request == rejected ? fallback : request;
    }

    void reject(int request, int previous)
    {
        rejected = request;
        // A failed preflight must retain the other LSFG version if active.
        fallback = previous != request && (f5_is_lsfg(previous) || previous == F5_ONE_FSR3)
                     ? previous : F5_ONE_MOTION;
    }

    void reset() { rejected = -1; fallback = F5_ONE_MOTION; }
};

static inline bool f4fg_draining(int state)
{
    return state == F4FG_LIVE_STOPPING || state == F4FG_LIVE_SWITCHING;
}

static inline int f4fg_next_state(bool enabled, int active, int target, bool settled)
{
    if (!enabled) return F4FG_LIVE_STOPPING;
    return settled && active != target ? F4FG_LIVE_SWITCHING : F4FG_LIVE_ON;
}

static inline bool f4fg_cpu_idle(bool presented, bool writer, int inflight, bool es_idle, bool views_returned)
{
    return presented && !writer && !inflight && es_idle && views_returned;
}

static inline bool f4fg_gpu_idle(bool chain, bool es, bool later)
{
    return (chain && es) || later;
}
