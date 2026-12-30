// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include "reg_layout.h"

#define VA_REG_DATA HX_REG_VA
static unsigned char module[] = HX_REG_LAYOUT_TAG;
#define _binary_vk_bin_start module
#define _binary_vk_bin_end (module + sizeof(module))
static uintptr_t unreadable, occupied;
static int cave_calls;
static char logbuf[4096];
#define out(...) snprintf(logbuf + strlen(logbuf), sizeof(logbuf) - strlen(logbuf), __VA_ARGS__)
static int rd(pid_t pid, uintptr_t addr, void *dst, size_t n) {
    (void)pid;
    memset(dst, 0, n);
    if (addr == unreadable)
        return -1;
    if (addr == occupied) {
        const uint64_t magic = REG_MAGIC;
        assert(n == sizeof(magic));
        memcpy(dst, &magic, n);
    }
    return 0;
}
static int one_cave_compute(pid_t pid, uintptr_t base) {
    (void)pid;
    (void)base;
    ++cave_calls;
    return 1;
}
#include "verify.inc"

static void check(uintptr_t failed, uintptr_t resident, int stale, const char *reason) {
    unreadable = failed;
    occupied = resident;
    module[0] = stale ? '!' : HX_REG_LAYOUT_TAG[0];
    cave_calls = 0;
    logbuf[0] = 0;
    assert(one_verify_game(1, 0) == (reason == NULL));
    assert(cave_calls == (reason == NULL));
    assert(!reason || strstr(logbuf, reason));
}
int main(void) {
    check(0xe7c5a80, 0, 0, "unreadable current registration at eboot+0xe7c5a80");
    check(0xe7c6000, 0, 0, "unreadable legacy registration at eboot+0xe7c6000");
    check(0, 0xe7c6000, 0, "older frame generation hook");
    check(0, 0xe7c5a80, 0, "already resident");
    check(0, 0, 1, "embedded module lacks");
    check(0, 0, 0, NULL);
    puts("registration: 5 refusals before cave computation and clean control passed");
}
