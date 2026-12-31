// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Shared host stubs around extracted MOTION and FSR3 admission and dispatch code.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#define G6_MVFG 1
constexpr uint32_t FG_RW = 1920, FG_RH = 1080, FSR3_MW = 960, FSR3_MH = 540;
static bool g_mv_pssr, g_f4fg_live_fail, g_f4fg_retrying, g_f4fg_on = true, lsfg_offered = true;
static volatile bool g_fg_size_blocked, g_fsr3_size_blocked, g_fg_snap_missing, g_fsr3_snap_missing;
static uint32_t g_fg_rw, g_fg_rh, g_fg_size_changes, g_gens = 1, logs, nosnap_logs;
static uint32_t g_fg_slot_w[3], g_fg_slot_h[3];
static uint64_t g_fg_slot_seq[3] = {~0ull, ~0ull, ~0ull}, g_fg_size_holds;
static uint32_t g_fg_src_w[3], g_fg_src_h[3], g_fg_early_views[3][2][8];
static bool g_fg_early_ready[3];
constexpr uint32_t FG_OW = 3840;
static volatile uint64_t g_es_last_hit, g_es_inserted[3];
static bool g_es_on = true, g_es_hooked = true;
static bool f4t_offered() { return lsfg_offered; }
// These fixtures exercise the default path. The guard suite covers armed snapshots.
static bool f4wg_ready() { return false; }
static uint32_t f5_gens_cap() { return 3; }
static void flog(const char *, const char *fmt, ...)
{
    ++logs;
    nosnap_logs += strstr(fmt, "without an early snapshot") != nullptr;
}
static bool taa_switch, taa_preset;
static bool sw_on(const char *path)
{
    return !strcmp(path, "/data/ps5-fg-earlysnap-taa") ? taa_switch :
           !strcmp(path, "/data/ps5-fg-patch-ps5-preset-taa") && taa_preset;
}
#include "gates.inc"

using VkCommandBuffer = unsigned;
struct fg_push { unsigned stale = 0, rw = 0, rh = 0, seq = 0; float s = 0; };
struct Dispatch { fg_push pc; unsigned w, h; };
static std::vector<Dispatch> passes;
static unsigned g_fg_set_snap, g_es_early_blocks, live_calls;
static uint64_t g_fg_last_seq;
static void fg_bad_count(int, const char *, unsigned) {}
static void fg_dispatch(unsigned, int, unsigned, fg_push pc, unsigned w, unsigned h)
{
    passes.push_back({pc, w, h});
    if (!(pc.stale & 4u))
        ++live_calls;
}
#include "snap.inc"
static bool record_motion(const uint32_t words[3][8], uint64_t seq)
{
    fg_push pc;
    pc.seq = seq;
    VkCommandBuffer cmd = 0;
#include "motion.inc"
    return true;
}

using VkDescriptorSet = unsigned;
constexpr unsigned VK_NULL_HANDLE = 0;
static unsigned g_fsr3_set_mv_prep_snap[3] = {1, 1, 1}, g_fsr3_set_mv_prep_snap_x4[3] = {1, 1, 1};
static unsigned g_mv_views[2] = {0, 1}, bound;
static uint64_t g_fsr3_last_seq;
static bool g_fsr3_snap_ok = true;
static void ps5vk_ps5_set_raw_view(unsigned i, const uint32_t *) { bound |= 1u << i; }

/* the admission part of fsr3_record, as built; true: the block records (bound: the live views it reads) */
static bool from_snap_seen;
static bool prepare(const uint32_t words[3][8], uint64_t seq, bool x4)
{
    uint32_t rw = 0, rh = 0;
    bool same_extent = false;
    bound = 0;
    g_fsr3_last_seq = 0;
#include "source.inc"
    from_snap_seen = from_snap;
    return true;
}
