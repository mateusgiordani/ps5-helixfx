/* fx_class.h - pure per-frame upscaler FX class ring for Frame Gen gating (v1.3).
 *
 * Replaces slow 500 ms poll-based FG holds during heavy screen-space filter
 * effects (L3+R3 Focus, heavy damage, Adrenaline). f4_apply_after records the
 * exact outcome for frame `g_es_next_frame` on the render thread; flip_hook
 * gates generation per frame via the lightweight skip_gen (bgens=0) path with
 * zero FG restart and zero history wipe.
 */
#pragma once
#include <stdint.h>

enum fx_cls_kind : uint8_t
{
    FXC_NONE = 0,    /* upscaler chain inactive (e.g. Game TAA): do not inhibit FG */
    FXC_PLAIN = 1,   /* normal 2-pass upscaler block inserted */
    FXC_MID = 2,     /* focus-mid 3-pass split block inserted */
    FXC_HELD = 3,    /* odd shape / mid_bad / mid_ud_hold -> game TAA picture shown */
    FXC_NOBLOCK = 4, /* notready / keymiss / noroom / nocb -> no upscaler block */
};

#define FXC_RING 16u
#define FXC_MASK (FXC_RING - 1u)
#define FXC_FLAG_FXCHG 0x08u /* mv_pub.in[13] or in[16] changed on this apply (effect onset/exit) */
#define FXC_FLAG_RESET 0x10u /* upscaler history reset on this frame */

static inline uint64_t fx_cls_pack(uint64_t frame, uint8_t cls, bool reset, bool fxchg)
{
    const uint64_t flags = (uint64_t)(cls & 0x07u) | (fxchg ? (uint64_t)FXC_FLAG_FXCHG : 0ull) |
                           (reset ? (uint64_t)FXC_FLAG_RESET : 0ull);
    return (frame << 8) | flags;
}

static inline bool fx_cls_match(uint64_t word, uint64_t frame, uint8_t *cls_out, bool *reset_out, bool *fxchg_out)
{
    if (word == 0ull || (word >> 8) != frame)
        return false;
    if (cls_out)
        *cls_out = (uint8_t)(word & 0x07u);
    if (fxchg_out)
        *fxchg_out = (word & FXC_FLAG_FXCHG) != 0ull;
    if (reset_out)
        *reset_out = (word & FXC_FLAG_RESET) != 0ull;
    return true;
}

/* Decide whether frame `frame` is safe to interpolate against `frame - 1`.
 * Returns true (allow FG) when:
 *   - Neither frame was tagged by an active neural upscaler (Game TAA), OR
 *   - Both `frame` and `frame - 1` have the SAME steady class (PLAIN, or MID
 *     when `!safe_mid`), with no history reset on `frame` and no FXCHG on
 *     either `frame` or `frame - 1`.
 * Returns false (route to skip_gen, bgens=0, no restart) on HELD, NOBLOCK,
 * class transitions (e.g. PLAIN<->MID<->HELD), RESET, or FXCHG +-1 frame.
 * Optional `reason_out`: 0=ok, 1=held, 2=noblock, 3=transition, 4=reset, 5=fxchg, 6=mid_safe. */
static inline bool fx_cls_ok(const volatile uint64_t ring[FXC_RING], uint64_t frame, bool safe_mid,
                             uint8_t *reason_out)
{
    if (reason_out)
        *reason_out = 0u;
    if (frame < 2u)
        return true;
    const uint64_t w_cur = __atomic_load_n(&ring[frame & FXC_MASK], __ATOMIC_ACQUIRE);
    const uint64_t w_prev = __atomic_load_n(&ring[(frame - 1u) & FXC_MASK], __ATOMIC_ACQUIRE);
    uint8_t c_cur = FXC_NONE, c_prev = FXC_NONE;
    bool r_cur = false, r_prev = false, x_cur = false, x_prev = false;
    const bool has_cur = fx_cls_match(w_cur, frame, &c_cur, &r_cur, &x_cur);
    const bool has_prev = fx_cls_match(w_prev, frame - 1u, &c_prev, &r_prev, &x_prev);
    if (!has_cur && !has_prev)
        return true; /* neural upscaler inactive (Game TAA): pass through */
    if (!has_cur)
        c_cur = FXC_NONE;
    if (!has_prev)
        c_prev = FXC_NONE;
    if (x_cur || x_prev)
    {
        if (reason_out)
            *reason_out = 5u;
        return false;
    }
    if (r_cur)
    {
        if (reason_out)
            *reason_out = 4u;
        return false;
    }
    if (c_cur == FXC_HELD || c_prev == FXC_HELD)
    {
        if (reason_out)
            *reason_out = 1u;
        return false;
    }
    if (c_cur == FXC_NOBLOCK || c_prev == FXC_NOBLOCK)
    {
        if (reason_out)
            *reason_out = 2u;
        return false;
    }
    if (safe_mid && (c_cur == FXC_MID || c_prev == FXC_MID))
    {
        if (reason_out)
            *reason_out = 6u;
        return false;
    }
    if (c_cur != c_prev)
    {
        if (reason_out)
            *reason_out = 3u;
        return false;
    }
    return c_cur == FXC_PLAIN || c_cur == FXC_MID || c_cur == FXC_NONE;
}
