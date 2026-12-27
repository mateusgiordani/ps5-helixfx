// SPDX-License-Identifier: GPL-3.0-only
/* ab_compare.h (v1.4.3b) - the rules behind the fast switching between the upscalers, with no console code: how long a
 * neural chain stays loaded under GAME TAA, the menu's compare button (R1 on the Upscaling page), the wait after an
 * Upscaler press, and the one-reset way from the game's 1440p to 4K. The callers (fsr4_f4.inc, menu.inc,
 * upscale_live.inc) give the clock: `now` and every limit are in the same unit - TSC ticks there, ns in
 * tests/ab_compare_test.cpp. A clock that steps back never wraps into "a very long time ago". */
#pragma once
#include <stdint.h>

#define AB_GRACE_NS 2000000000ull   /* a warm chain is kept this long whatever wants its memory (as up to v1.4.3) */
#define AB_HOLD_NS 60000000000ull   /* ... and this long while nothing wants it */
#define AB_FREE_MIN (80ull << 20)   /* less free than this: the chain goes back after the grace (F4FG_HEADROOM) */
#define AB_COMPARE_NS 60000000000ull
#define AB_PRESS_NS 600000000ull    /* the Upscaler row settles before its switches are written */
#define AB_ONE_RESET_NS 2000000000ull

/* `limit` or more between the two, in either direction: a few ticks back between two cores are "just now", a clock set
 * far back ends a wait instead of stretching it */
static inline bool ab_elapsed(uint64_t t0, uint64_t now, uint64_t limit)
{
    return (now >= t0 ? now - t0 : t0 - now) >= limit;
}

/* ---- A. the warm hold (the worker, twice a second) ---- */
enum
{
    AB_HOLD_KEEP,
    AB_HOLD_TIME,  /* the time is up */
    AB_HOLD_FG,    /* a frame generator waits for memory, or is being built */
    AB_HOLD_MEMORY /* the kernel is short */
};
struct ab_hold
{
    bool run;
    uint64_t t0;
};
/* idle: a loaded chain with GAME TAA selected. comparing: the compare button took the picture to GAME TAA - the chain is
 * coming back and costs nothing over the picked mode, so it stays whatever the memory says. A pick of another family or
 * size is not judged here: f4_tick drains the chain for it at once */
static inline int ab_hold_step(ab_hold &h, bool idle, bool comparing, bool fg_waits, uint64_t free_bytes, uint64_t now,
                               uint64_t grace, uint64_t limit)
{
    if (!idle || comparing)
    {
        h.run = false;
        return AB_HOLD_KEEP;
    }
    if (!h.run || now < h.t0) /* the clock stepped back: the hold starts over */
        h.run = true, h.t0 = now;
    const uint64_t held = now - h.t0;
    if (held < grace)
        return AB_HOLD_KEEP;
    if (fg_waits)
        return AB_HOLD_FG;
    if (free_bytes < AB_FREE_MIN)
        return AB_HOLD_MEMORY;
    return held >= limit ? AB_HOLD_TIME : AB_HOLD_KEEP;
}

/* ---- B. the compare button ---- */
/* R1 alone: never while a button of the menu's shortcut is down with it (menu_key.h, L1 + R1 + touchpad) */
static inline bool ab_compare_button(uint32_t pressed, uint32_t held, uint32_t r1, uint32_t chord)
{
    return (pressed & r1) != 0 && (held & chord) == 0;
}
enum
{
    AB_CMP_REFUSED,
    AB_CMP_ON,
    AB_CMP_OFF
};
struct ab_compare
{
    volatile int on; /* the picture is GAME TAA's while the pick stays: written under the pad lock, read anywhere */
    uint64_t t0;
    uint32_t resets; /* the game's resets that had run when it went on */
};
static inline bool ab_compare_on(const ab_compare &c)
{
    return __atomic_load_n(&c.on, __ATOMIC_ACQUIRE) != 0;
}
static inline void ab_compare_end(ab_compare &c)
{
    __atomic_store_n(&c.on, 0, __ATOMIC_RELEASE);
}
/* ready: the picked model's chain is live, and no pick or reset is on its way */
static inline int ab_compare_press(ab_compare &c, bool ready, uint32_t resets, uint64_t now)
{
    if (ab_compare_on(c))
    {
        ab_compare_end(c);
        return AB_CMP_OFF;
    }
    if (!ready)
        return AB_CMP_REFUSED;
    c.t0 = now;
    c.resets = resets;
    __atomic_store_n(&c.on, 1, __ATOMIC_RELEASE);
    return AB_CMP_ON;
}
/* the override ends by itself. shown: the menu is open on the page that says a comparison runs */
static inline bool ab_compare_over(const ab_compare &c, bool shown, bool resetting, uint32_t resets, bool chain,
                                   uint64_t now, uint64_t limit)
{
    return ab_compare_on(c) &&
           (!shown || resetting || resets != c.resets || !chain || ab_elapsed(c.t0, now, limit));
}

/* ---- D. the Upscaler row: press_t the last press on it, 0 none waits ---- */
static inline bool ab_press_waits(uint64_t press_t, uint64_t now, uint64_t limit)
{
    return press_t != 0 && !ab_elapsed(press_t, now, limit);
}

/* ---- C. one reset from the game's 1440p to a lower render at 4K ---- */
struct ab_one_reset
{
    bool run;
    uint64_t t0;
};
/* only_part: a mode would go to the game now that Output 4K, wanted and still on its way, replaces with a second reset.
 * True: leave the images as they are. Once the time is up it stays up until only_part has gone away */
static inline bool ab_one_reset_wait(ab_one_reset &h, bool only_part, uint64_t now, uint64_t limit)
{
    if (!only_part)
    {
        h.run = false;
        return false;
    }
    if (!h.run)
        h.run = true, h.t0 = now;
    return !ab_elapsed(h.t0, now, limit);
}
