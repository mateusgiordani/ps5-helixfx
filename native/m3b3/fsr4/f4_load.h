// SPDX-License-Identifier: GPL-3.0-only
// A chain's load: how far it is and why it failed (for the menu), what it cost (for the log).
// The worker writes, the menu reads: the words are atomic, a reason is complete before the state that shows it.
#pragma once
#include <stdint.h>
#include <stdio.h>

enum
{
    F4L_NONE = 0,
    F4L_LOADING,
    F4L_READY,
    F4L_FAILED
};
static struct
{
    volatile int state, var, step, steps;
    char why[2][56]; /* short: one menu line (why_i: the one to read) */
    volatile uint32_t why_i;
    /* the worker's: ns */
    uint64_t t0, read_ns, compile_ns, memory_ns, longest_ns;
    uint32_t kernels, ticks;
} g_f4_load;

// A pause may keep the last key, but never resume a different or disabled model.
static bool f4_build_wanted(int mode, int family, bool enabled, int want, int building)
{
    return enabled && mode == family + 1 && want == building;
}

static void f4_load_begin(int var, uint64_t now)
{
    __atomic_store_n(&g_f4_load.state, F4L_NONE, __ATOMIC_RELEASE);
    g_f4_load.t0 = now;
    g_f4_load.read_ns = g_f4_load.compile_ns = g_f4_load.memory_ns = g_f4_load.longest_ns = 0;
    g_f4_load.kernels = g_f4_load.ticks = 0;
    __atomic_store_n(&g_f4_load.step, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_f4_load.steps, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_f4_load.var, var, __ATOMIC_RELAXED);
    __atomic_store_n(&g_f4_load.state, F4L_LOADING, __ATOMIC_RELEASE);
}
static void f4_load_at(int step, int steps)
{
    __atomic_store_n(&g_f4_load.steps, steps, __ATOMIC_RELAXED);
    __atomic_store_n(&g_f4_load.step, step, __ATOMIC_RELEASE);
}
static void f4_load_failed(const char *why)
{
    const uint32_t version = 1u + __atomic_load_n(&g_f4_load.why_i, __ATOMIC_RELAXED);
    const unsigned i = version & 1u;
    // The menu may be preempted across two failures and still hold the reused slot.
    char text[sizeof(g_f4_load.why[i])] = {};
    snprintf(text, sizeof(text), "%s", why);
    for (size_t k = 0; k < sizeof(text); ++k)
        __atomic_store_n(&g_f4_load.why[i][k], text[k], __ATOMIC_RELAXED);
    __atomic_store_n(&g_f4_load.why_i, version, __ATOMIC_RELEASE);
    __atomic_store_n(&g_f4_load.state, F4L_FAILED, __ATOMIC_RELEASE);
}
/* the menu's two lines for chain `var`, or false: nothing to say about it */
static bool f4_load_text(int var, char *l1, size_t c1, const char **l2)
{
    const int st = __atomic_load_n(&g_f4_load.state, __ATOMIC_ACQUIRE);
    if (var < 0 || __atomic_load_n(&g_f4_load.var, __ATOMIC_RELAXED) != var)
        return false;
    if (st == F4L_LOADING)
    {
        const int n = __atomic_load_n(&g_f4_load.step, __ATOMIC_ACQUIRE), of = __atomic_load_n(&g_f4_load.steps, __ATOMIC_RELAXED);
        int pct = of > 0 ? n * 100 / of : 0;
        pct = pct < 0 ? 0 : pct > 99 ? 99 : pct;
        snprintf(l1, c1, "Loading the model: %d%%.", pct);
        *l2 = "GAME TAA shows until it is ready.";
        return true;
    }
    if (st == F4L_FAILED)
    {
        const uint32_t version = __atomic_load_n(&g_f4_load.why_i, __ATOMIC_ACQUIRE);
        const unsigned i = version & 1u;
        char text[sizeof(g_f4_load.why[i])] = {};
        for (size_t k = 0; k + 1 < sizeof(text); ++k)
            text[k] = __atomic_load_n(&g_f4_load.why[i][k], __ATOMIC_RELAXED);
        if (version != __atomic_load_n(&g_f4_load.why_i, __ATOMIC_ACQUIRE) ||
            st != __atomic_load_n(&g_f4_load.state, __ATOMIC_ACQUIRE) ||
            var != __atomic_load_n(&g_f4_load.var, __ATOMIC_RELAXED))
            return false;
        snprintf(l1, c1, "Not loaded: %s.", text);
        *l2 = "GAME TAA shows. To retry: GAME TAA, then this again.";
        return true;
    }
    return false;
}
/* changes when f4_load_text's lines do (in steps of about a tenth: the page is drawn again for each) */
static uint32_t f4_load_key(void)
{
    const int st = __atomic_load_n(&g_f4_load.state, __ATOMIC_ACQUIRE), of = __atomic_load_n(&g_f4_load.steps, __ATOMIC_RELAXED);
    const int n = __atomic_load_n(&g_f4_load.step, __ATOMIC_ACQUIRE);
    return (uint32_t)st + 4u * (uint32_t)(st == F4L_LOADING && of > 0 ? n * 10 / of : 0) +
           64u * (uint32_t)(__atomic_load_n(&g_f4_load.var, __ATOMIC_RELAXED) + 1);
}
