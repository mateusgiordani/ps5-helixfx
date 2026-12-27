// SPDX-License-Identifier: GPL-3.0-only
// Immutable paths, dense housekeeping traversal, append-only open-addressed index.
// The low bit is the visible value. The pending bit protects menu writes during stat.
#pragma once
enum { SW_MAX = 512, SW_BUCKETS = 1024, SW_PENDING = 2 };
struct sw_ent
{
    char path[64];
    int state;
};
static sw_ent g_sw[SW_MAX];
static uint16_t g_sw_index[SW_BUCKETS]; // dense index + 1, zero ends a probe
static int g_sw_n, g_sw_lock;
static volatile bool g_hk_failed = false;
static unsigned g_sw_overflow;

static int sw_find(const char *path, unsigned *empty = nullptr)
{
    uint32_t h = 2166136261u;
    for (const char *p = path; *p; ++p)
        h = (h ^ (unsigned char)*p) * 16777619u;
    for (unsigned b = h & (SW_BUCKETS - 1); ; b = (b + 1) & (SW_BUCKETS - 1))
    {
        const int i = __atomic_load_n(&g_sw_index[b], __ATOMIC_ACQUIRE) - 1;
        if (i < 0)
        {
            if (empty) *empty = b;
            return -1;
        }
        if (strcmp(g_sw[i].path, path) == 0)
            return i;
    }
}

static int sw_add(const char *path, int on)
{
    while (__atomic_exchange_n(&g_sw_lock, 1, __ATOMIC_ACQUIRE))
        __asm__ volatile("pause");
    unsigned b;
    int i = sw_find(path, &b);
    if (i < 0)
    {
        const int n = __atomic_load_n(&g_sw_n, __ATOMIC_RELAXED);
        if (n < SW_MAX && strlen(path) < sizeof(g_sw[0].path))
        {
            i = n;
            strcpy(g_sw[i].path, path);
            g_sw[i].state = on;
            __atomic_store_n(&g_sw_index[b], i + 1, __ATOMIC_RELEASE);
            __atomic_store_n(&g_sw_n, i + 1, __ATOMIC_RELEASE);
        }
        else
            __atomic_fetch_add(&g_sw_overflow, 1u, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&g_sw_lock, 0, __ATOMIC_RELEASE);
    return i;
}

static bool sw_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static bool sw_on(const char *path)
{
    if (__atomic_load_n(&g_hk_failed, __ATOMIC_ACQUIRE))
        return sw_exists(path);
    int i = sw_find(path);
    if (i < 0)
    {
        const bool on = sw_exists(path);
        i = sw_add(path, on);
        if (i < 0) return on;
    }
    return (__atomic_load_n(&g_sw[i].state, __ATOMIC_ACQUIRE) & 1) != 0;
}

static void sw_write(const char *path, bool on)
{
    if (on)
        (void)mkdir(path, 0777);
    else if (rmdir(path) != 0)
        (void)unlink(path);
}

static void sw_set(const char *path, bool on)
{
    int i = sw_find(path);
    if (i < 0) i = sw_add(path, on);
    const bool direct = i < 0 || __atomic_load_n(&g_hk_failed, __ATOMIC_ACQUIRE);
    if (i >= 0)
        __atomic_store_n(&g_sw[i].state, (direct ? 0 : SW_PENDING) | (int)on, __ATOMIC_RELEASE);
    if (direct) sw_write(path, on);
}

static void sw_housekeep(bool refresh)
{
    const int n = __atomic_load_n(&g_sw_n, __ATOMIC_ACQUIRE);
    for (int i = 0; i < n; ++i)
    {
        sw_ent &e = g_sw[i];
        int state = __atomic_load_n(&e.state, __ATOMIC_ACQUIRE);
        if (state & SW_PENDING)
        {
            // Clear before I/O so any newer write remains pending for the next pass.
            state = __atomic_fetch_and(&e.state, 1, __ATOMIC_ACQ_REL);
            sw_write(e.path, (state & 1) != 0);
            continue;
        }
        if (refresh)
        {
            const int on = sw_exists(e.path);
            __atomic_compare_exchange_n(&e.state, &state, on, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        }
    }
}
