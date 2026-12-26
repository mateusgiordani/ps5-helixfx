/* l60_pace.h - pure host-testable pacing helper for LOCK 60 FG (v1.3).
 *
 * Keeps the 60 Hz display phase accumulator decoupled from PS5 syscalls so the
 * full 30..60 fps + jitter + drop-debt matrix is verified on host.
 *
 * Stage A (default, zero extra GPU cost):
 *   - Real frames are presented as rendered; the accumulator decides 0 vs 1
 *     generated frame per real frame so total output locks to 60.00 Hz.
 *   - Generated frames use t = 0.5f (provably stride-optimal when real frames
 *     are not resampled, and keeps mvfg.comp's `pc.t < 0.5 ? A : B` fallbacks
 *     from pulling emissive / bloom / car-light pixels from previous frame A).
 *   - Opt-in legacy phase formula (`phase_t_legacy = true`, /data/ps5-fg-l60-phase-t)
 *     preserves v1.2.1's `clamp((slot - acc0) / dt, 0.20, 0.80)` for A/B testing.
 */
#pragma once
#include <stdint.h>

// Record every real frame. A skipped slot still primes depth and optical flow.
static inline bool l60_fsr3_prime(uint64_t seq, uint64_t *last, bool skip, bool cold)
{
    const bool prime = skip || cold || *last != seq - 1ull;
    *last = seq;
    return prime;
}

/* E1: exact 60 Hz display slot in TSC ticks, independent of g_hold2 / step_known.
 * At 60 Hz (vb ~= 16.67 ms): returns 1 * vb.
 * At 120 Hz (vb ~= 8.33 ms): returns 2 * vb (16.67 ms). */
static inline uint64_t l60_slot_ticks(uint64_t vb, uint64_t tsc_hz)
{
    if (vb == 0)
        return 0;
    if (tsc_hz == 0)
        return vb;
    /* round((tsc_hz / 60) / vb) = (tsc_hz + 30 * vb) / (60 * vb) */
    const uint64_t denom = 60ull * vb;
    uint64_t mult = (tsc_hz + denom / 2ull) / denom;
    if (mult < 1u)
        mult = 1u;
    if (mult > 4u)
        mult = 4u;
    return vb * mult;
}

/* E3: fold any dropped generated slots from present_now's late_drop back into
 * the accumulator so LOCK 60 re-phases instead of leaping 2 slots at once. */
static inline void l60_apply_drop_debt(uint64_t *acc, uint64_t slot, uint32_t drops)
{
    if (!acc || slot == 0 || drops == 0)
        return;
    const uint64_t sub = (uint64_t)drops * slot;
    *acc = *acc > sub ? (*acc - sub) : 0ull;
}

/* Advance LOCK 60 FG by one real-frame interval `dt` (raw TSC ticks).
 * `force_real_only`: when true (e.g., FX class transition / HELD / RESET),
 * emits 0 generated frames and accounts the accumulator as real-only. */
static inline void l60_step(uint64_t dt_raw, uint64_t slot, uint64_t *acc, bool phase_t_legacy, bool force_real_only,
                            uint8_t *gen_out, float *t_out)
{
    if (!acc || !gen_out || !t_out || slot == 0)
    {
        if (gen_out)
            *gen_out = 0u;
        if (t_out)
            *t_out = 0.5f;
        return;
    }
    uint64_t dt = dt_raw;
    if (dt < slot / 2u)
        dt = slot / 2u;
    if (dt > slot * 4u)
        dt = slot * 4u;
    const uint64_t acc0 = *acc;
    const uint64_t total = acc0 + dt;
    if (force_real_only || total < slot * 2u)
    {
        *gen_out = 0u;
        *t_out = 0.5f;
        const uint64_t rem = total >= slot ? (total - slot) : 0ull;
        *acc = rem < slot ? rem : (slot - 1u);
        return;
    }
    *gen_out = 1u;
    if (phase_t_legacy)
    {
        const double num = acc0 < slot ? (double)(slot - acc0) : 0.0;
        float t = (float)(num / (double)dt);
        if (t < 0.20f)
            t = 0.20f;
        if (t > 0.80f)
            t = 0.80f;
        *t_out = t;
    }
    else
        *t_out = 0.5f;
    const uint64_t rem = total - slot * 2u;
    *acc = rem < slot ? rem : (slot - 1u);
}
