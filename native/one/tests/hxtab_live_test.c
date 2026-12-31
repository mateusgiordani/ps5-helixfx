/* SPDX-License-Identifier: GPL-3.0-only
 * Host test of the payload's side (hxtab_live.inc, the code ps5fg.c includes): off without the switch, finds the one
 * mailbox, answers REFUSED and writes nothing else. The "game" is a zero image, the module a buffer. */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "../cave_layout.h"
#include "../../m3b3/hxtab_sync.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
#define IMAGE 0xe803000u
static uint8_t *image;
static _Alignas(64) uint8_t module[3 * 65536 + 128];
static int g_flag, g_stats, g_rds, g_wrs, g_cave = 1;
static uint8_t g_cl_pad;
static char g_out[512];
static int test_stat(const char *p, struct stat *st) { (void)st; g_stats++; CHECK(!strcmp(p, "/data/ps5-fg-native-tab")); return g_flag ? 0 : -1; }
#define stat(p, s) test_stat(p, s)
static void out(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g_out, sizeof g_out, fmt, ap); va_end(ap); }
static int unreadable;
static int rd(pid_t pid, uintptr_t at, void *dst, size_t n) { CHECK(pid == 7); g_rds++; if (unreadable && g_rds == 1) return -1; memcpy(dst, (void *)at, n); return 0; }
static int wr(pid_t pid, uintptr_t at, const void *src, size_t n) {
    CHECK(pid == 7 && n <= 64 && at >= (uintptr_t)module && at + n <= (uintptr_t)module + sizeof module); /* never the game */
    g_wrs++;
    memcpy((void *)at, src, n);
    return 0;
}
static intptr_t kernel_dynlib_mapbase_addr(pid_t pid, int h) { CHECK(pid == 7 && !h); return (intptr_t)image; }
static int one_cave_compute(pid_t pid, uintptr_t base) { CHECK(pid == 7 && base == (uintptr_t)image); return g_cave; }
#include "../hxtab_live.inc"

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "";
    image = mmap(NULL, IMAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    CHECK(image != MAP_FAILED);
    struct hxs_mailbox *m = (struct hxs_mailbox *)(module + 2 * 65536 + 64);
    *m = (struct hxs_mailbox)HXS_INIT;
    const uintptr_t at = (uintptr_t)module;
#define POLL() one_native_tab_poll(7, at, sizeof module)
    if (!strcmp(mode, "off")) {
        for (int i = 0; i < 5; ++i) POLL();
        CHECK(g_stats == 1 && !g_rds && !g_wrs && !g_out[0]);
        return 0;
    }
    CHECK(!nt_find(7, at, 2 * 65536 + 64 + sizeof(*m) - 1));
    g_rds = 0;
    g_flag = 1;
    unreadable = !strcmp(mode, "unreadable");
    if (!strcmp(mode, "two")) memcpy(module + 64, m, 64);
    if (!strcmp(mode, "none")) m->magic1 = 0;
    if (!strcmp(mode, "cave")) g_cave = 0;
    if (!strcmp(mode, "original")) { /* every preimage right: the missing evidence alone says no */
        memcpy(image + GX_SITE, GX_SITE_ORIG, 8);
        memcpy(image + GT_SITE, GT_SITE_ORIG, 8);
        memcpy(image + GT_BLOCK, GT_BLOCK_ORIG, GT_BLOCK_LEN);
        const uint64_t vt[3] = {(uintptr_t)image + GX_VT_FIRST, 0, (uintptr_t)image + GX_VT_TEXT};
        memcpy(image + GX_VT, vt, sizeof vt);
        for (int i = 0; i < 4; ++i) memcpy(image + HXB_VI[i].va, HXB_VI[i].orig, HXB_VI[i].len);
    }
    POLL();
    CHECK(!g_wrs && !m->grant);
    hxs_open(m);
    POLL();
    if (unreadable || !strcmp(mode, "two") || !strcmp(mode, "none") || !strcmp(mode, "cave")) {
        CHECK(!g_wrs && !m->grant && strstr(g_out, "overlay stays"));
        return 0;
    }
    CHECK(m->grant == HXS_G_REFUSED && m->reason == (uint32_t)(!strcmp(mode, "original") ? HXB_NO_EXCLUSIVE : HXB_FOREIGN));
    CHECK(g_wrs == 2 && strstr(g_out, "checks only"));
    const int rds = g_rds;
    POLL();
    CHECK(g_rds == rds && g_wrs == 2); /* once a launch */
    return 0;
}
