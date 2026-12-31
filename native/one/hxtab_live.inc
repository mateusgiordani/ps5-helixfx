/* SPDX-License-Identifier: GPL-3.0-only
 * hxtab_live.inc (included by ps5fg.c after cave.inc) - v1.5b, only with /data/ps5-fg-native-tab: finds the module's
 * mailbox while its bring-up runs and answers it (hxtab_bridge.h).
 *
 * NOT ARMED: three things the install needs are not known on hardware yet, and are passed as "not known" - how to add
 * rows to the game's Settings page (52BF070 / 52C0010 are not traced), a check that no game thread stands in the
 * sites, and that VI-Patch's payload cannot write at the same time. So hxb_install reads and compares the sites, says
 * what it found, and answers REFUSED: the only bytes written are the mailbox's two answer words, in the module's own
 * memory, and the overlay stays as it is. */
#include "hxtab_bridge.h"

#define NT_CHUNK 65536u
static int nt_rd(void *ctx, uint64_t va, void *dst, size_t n) { return rd(*(pid_t *)ctx, va, dst, n); }
static int nt_wr(void *ctx, uint64_t va, const void *src, size_t n) {
    for (size_t at = 0; at < n; at += 64) /* wr reads back at most 64 bytes at a time */
        if (wr(*(pid_t *)ctx, va + at, (const uint8_t *)src + at, n - at < 64 ? n - at : 64) != 0)
            return -1;
    return 0;
}

/* the one mailbox in the module's image: 0 none, or more than one */
static uint64_t nt_find(pid_t pid, uint64_t at, uint64_t size) {
    if (!hx_valid(at, size) || at % 64 || size < sizeof(struct hxs_mailbox)) return 0;
    static uint8_t buf[NT_CHUNK];
    const uint64_t magic[2] = {HXS_MAGIC0, HXS_MAGIC1};
    uint64_t found = 0;
    for (uint64_t off = 0; off < size; off += NT_CHUNK) {
        const size_t n = size - off < NT_CHUNK ? (size_t)(size - off) : NT_CHUNK;
        if (rd(pid, at + off, buf, n) != 0)
            return 0;
        for (size_t i = 0; i + sizeof(magic) <= n; i += 64)
            if (memcmp(buf + i, magic, sizeof(magic)) == 0) {
                if (found || off + i > size - sizeof(struct hxs_mailbox))
                    return 0;
                found = at + off + i;
            }
    }
    return found;
}

void one_native_tab_poll(int pid_, uintptr_t ldbase, uint64_t size);
void one_native_tab_poll(int pid_, uintptr_t ldbase, uint64_t size) {
    static int state = 0; /* 0 not looked at, 1 waiting for the module to open it, 2 over */
    static uint64_t box;
    static struct hxb_tx tx;
    pid_t pid = (pid_t)pid_;
    if (state == 2)
        return;
    if (state == 0) {
        struct stat st;
        if (stat("/data/ps5-fg-native-tab", &st) != 0) {
            state = 2;
            return;
        }
        box = nt_find(pid, ldbase, size);
        if (!box) {
            out("native tab: no mailbox in the module (another version) - the overlay stays\n");
            state = 2;
            return;
        }
        state = 1;
    }
    if (!hx_valid(ldbase, size) || size < sizeof(struct hxs_mailbox) || box < ldbase ||
        box - ldbase > size - sizeof(struct hxs_mailbox)) {
        state = 2;
        return;
    }
    uint64_t self = 0;
    if (rd(pid, box + offsetof(struct hxs_mailbox, self), &self, 8) != 0 || !self)
        return;
    state = 2;
    const uintptr_t base = (uintptr_t)kernel_dynlib_mapbase_addr(pid, 0);
    if (!base || !one_cave_compute(pid, base)) {
        out("native tab: the game's code area is not known - the overlay stays\n");
        return; /* no answer: the module goes on with the overlay after its wait */
    }
    const struct hxb_ops ops = {&pid, nt_rd, nt_wr, NULL, NULL, NULL};
    const struct hxb_in in = {
        .enabled = 1, .exclusive = 0, .base = base, .mailbox = box,
        .module = {ldbase, size},
        .gx_stub = base + CL_LO, .gt_stub = base + CL_LO + HX_GX_MAX, /* not reached: no place is picked before the evidence */
        .pad = g_cl_pad,
    };
    const enum hxb_reason why = hxb_install(&ops, &in, &tx);
    out("native tab: TEST, checks only - %s (%d): nothing written into the game, the overlay stays\n", HXB_WHY[why], (int)why);
}
