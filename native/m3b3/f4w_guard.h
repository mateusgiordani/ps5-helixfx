// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#define F4WG_SWITCH "/data/ps5-fg-f4w-guard"
#define F4WG_NOGUARD "/data/ps5-fg-noguard"

static constexpr uint64_t F4WG_N = 1920ull * 1080;
static constexpr uint64_t F4WG_SNAP = 24 * F4WG_N;
static constexpr uint64_t F4WG_KEYS = 524288 + 4 * F4WG_N;
static constexpr uint64_t F4WG_UI = 6ull * 3840 * 2160 / 8 + 3 * 4096 * 4;
static constexpr uint64_t F4WG_BYTES = F4WG_SNAP + F4WG_KEYS + F4WG_UI;
static constexpr uint64_t F4WG_POOL = 64ull << 20;
static constexpr uint64_t F4WG_EXTRA = 8ull << 20; // driver code, descriptors and scratch reserve
static constexpr uint64_t F4WG_KEEP = 80ull << 20;
static constexpr uint64_t F4WG_TAIL = 16ull << 20; // unused module-heap chunk end before each compile
static constexpr uint32_t F4WG_SAY = 30; // blocks without one application before the reasons are logged
static constexpr int f4wg_passes[] = {0, 7, 9, 11};
static constexpr unsigned f4wg_stages[] = {0, 1, 2, 4, 3};

static inline const char *f4wg_status(bool enabled, bool active)
{
    return active    ? "F4W active (4-pass, 61.9 MiB)"
           : enabled ? "inactive in F4W"
                     : "inactive in F4W (enable " F4WG_SWITCH ")";
}

static inline bool f4wg_room(uint64_t big, uint64_t sum)
{
    return big >= F4WG_POOL && sum >= F4WG_POOL + F4WG_EXTRA + F4WG_KEEP;
}

// The counters only ever rise. A refused request or a full arena means part of
// the compile went to the game's heap, or got no memory at all.
struct F4wgHeap
{
    unsigned long long refused, full;
};
static inline const char *f4wg_heap_stop(const F4wgHeap &before, const F4wgHeap &now)
{
    return now.refused > before.refused ? "module heap refused a request"
           : now.full > before.full     ? "compile arena full"
                                        : nullptr;
}

enum F4wgWhy
{
    F4WG_WHY_NOGUARD,
    F4WG_WHY_RESET,
    F4WG_WHY_VIEWS,
    F4WG_WHY_SNAPSHOT,
    F4WG_WHY_SIZE,
    F4WG_WHY_SEQ,
    F4WG_WHY_DCB,
    F4WG_WHY_N
};
// Counts only blocks whose generated frame is shown. Stale and cut blocks are
// held back by the caller and have their own counter.
struct F4wgTally
{
    uint64_t applied, rejected, why[F4WG_WHY_N];
    bool apply() { return ++applied == 1; }
    bool reject(F4wgWhy w)
    {
        ++why[w];
        return ++rejected == F4WG_SAY && !applied;
    }
};

struct F4wgHistory
{
    uint64_t last, layer;
    unsigned valid;
    bool advance(uint64_t seq, uint64_t base, bool reset)
    {
        if (reset || !base || base != layer || seq != last + 1)
            valid = 0;
        last = seq;
        layer = base;
        const bool pair = valid >= 2;
        if (base && valid < 4)
            ++valid;
        return pair;
    }
};
