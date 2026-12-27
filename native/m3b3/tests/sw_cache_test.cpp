// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

static int stats;
static void sw_set(const char *, bool);
static bool race;
static int counted_stat(const char *path, struct stat *st)
{
    ++stats;
    const int rc = stat(path, st);
    if (race)
    {
        race = false;
        sw_set(path, true); // menu write between sampling and publishing
    }
    return rc;
}
#define stat(...) counted_stat(__VA_ARGS__)
#include "../sw_cache.h"
#undef stat

int main()
{
    char paths[SW_MAX + 1][64];
    for (int i = 0; i <= SW_MAX; ++i)
        snprintf(paths[i], sizeof(paths[i]), "ps5-fg-switch-%d", i);
    for (int i = 0; i < SW_MAX; ++i)
    {
        if (i % 3 == 1) assert(mkdir(paths[i], 0700) == 0);
        assert(sw_on(paths[i]) == (i % 3 == 1));
        assert(sw_find(paths[i]) == i);
    }
    for (int pass = 0; pass < 100; ++pass)
        for (int i = SW_MAX - 1; i >= 0; --i)
            assert(sw_on(paths[i]) == (i % 3 == 1));
    assert(stats == SW_MAX && !g_sw_overflow);
    assert(mkdir(paths[3], 0700) == 0 && rmdir(paths[4]) == 0);
    assert(!sw_on(paths[3]) && sw_on(paths[4]));
    sw_set(paths[2], true);
    sw_set(paths[1], false);
    assert(sw_on(paths[2]) && !sw_on(paths[1]) && access(paths[2], F_OK) != 0);
    sw_housekeep(false);
    assert(stats == SW_MAX && access(paths[2], F_OK) == 0 && access(paths[1], F_OK) != 0);
    race = true;
    sw_housekeep(true);
    assert(stats == 2 * SW_MAX && sw_on(paths[0]) && sw_on(paths[3]) && !sw_on(paths[4]));
    sw_housekeep(false);
    assert(access(paths[0], F_OK) == 0);
    sw_set(paths[SW_MAX], true);
    assert(sw_on(paths[SW_MAX]) && g_sw_overflow == 2);
    sw_set(paths[SW_MAX], false);
    assert(!sw_on(paths[SW_MAX]));
    sw_set(paths[0], false);
    __atomic_store_n(&g_hk_failed, true, __ATOMIC_RELEASE);
    sw_housekeep(false);
    assert(!sw_on(paths[0]));
    sw_set(paths[0], true);
    assert(sw_on(paths[0]) && rmdir(paths[0]) == 0 && !sw_on(paths[0]));
    FILE *f = fopen(paths[0], "w");
    assert(f && !fclose(f));
    sw_set(paths[0], false);
    assert(!sw_on(paths[0]));
    puts("PASS 512 distinct keys, 51200 warm reads without stat, external refresh, menu race, overflow and failed HK");
}
