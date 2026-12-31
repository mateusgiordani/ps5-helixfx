/* SPDX-License-Identifier: GPL-3.0-only
 * Host test of hxtab_bridge.h and ../m3b3/hxtab_sync.h: the install transaction against a fake game image, the
 * coexistence matrix, a failure at every single read and write, and the mailbox's round trip. No game data: the image
 * is zeros plus the short preimages the headers carry. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "../hxtab_bridge.h"

static unsigned long checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); \
    printf(__VA_ARGS__); puts(""); exit(1); } } while (0)

#define BASE UINT64_C(0x900000000)
#define IMAGE 0xe803000u
#define BOX (BASE + UINT64_C(0x20000000))
#define GXS 0x8f69300u
#define GTS 0x8f69400u
static uint8_t *image;
static _Alignas(64) struct hxs_mailbox box;

/* the fake process */
static struct {
    int n, rds, wrs, game_wrs, fail_rd, fail_wr, partial, evil_rd, quiet, quiet_n, unquiet_at, rows_rc, rows_in, off_rc;
    int observe, observed;
    void (*evil)(void);
} f;
static uint8_t *at(uint64_t va, size_t n) {
    if (va >= BASE && va + n <= BASE + IMAGE) return image + (va - BASE);
    if (va >= BOX && va + n <= BOX + sizeof box) return (uint8_t *)&box + (va - BOX);
    return NULL;
}
static int f_rd(void *c, uint64_t va, void *dst, size_t n) {
    (void)c;
    ++f.rds;
    if (f.observe && !f.observed && va == BOX + offsetof(struct hxs_mailbox, grant) && box.grant == HXS_G_READY) {
        f.observed = 1;
        box.decision = 3; /* module chose ZERO immediately before readback failed */
        return -1;
    }
    if (f.evil && f.rds == f.evil_rd) f.evil();
    const uint8_t *p = at(va, n);
    if (!p || f.rds == f.fail_rd) return -1;
    memcpy(dst, p, n);
    return 0;
}
static int in_span(uint64_t va, size_t n, uint64_t lo, size_t len) { return va >= lo && va + n <= lo + len; }
static int f_wr(void *c, uint64_t va, const void *src, size_t n) {
    (void)c;
    ++f.wrs;
    /* the whole list of what may ever be written: anything else is a live-write hole */
    const int game = in_span(va, n, BASE + GX_SITE, 5) || in_span(va, n, BASE + GT_SITE, 8) ||
                     in_span(va, n, BASE + GXS, HX_GX_MAX) || in_span(va, n, BASE + GTS, HX_GT_MAX);
    const int mail = in_span(va, n, BOX + offsetof(struct hxs_mailbox, grant), 8) ||
                     in_span(va, n, BOX + offsetof(struct hxs_mailbox, block), HX_MODULE_BYTES);
    CHECK(game || mail, "a write at %#llx + %zu", (unsigned long long)va, n);
    f.game_wrs += game;
    uint8_t *p = at(va, n);
    if (f.wrs == f.fail_wr) {
        if (f.partial) memcpy(p, src, n / 2);
        return -1;
    }
    memcpy(p, src, n);
    if (box.grant == HXS_G_REVOKED && !f.observe) box.decision = 1;
    return 0;
}
static int f_quiet(void *c) { (void)c; ++f.quiet_n; return f.unquiet_at == f.quiet_n ? 0 : f.quiet; }
static int f_rows(void *c, uint64_t block, uint64_t slots) {
    (void)c;
    CHECK(block == BOX + offsetof(struct hxs_mailbox, block) && slots == BOX + offsetof(struct hxs_mailbox, slot), "row ABI");
    CHECK(!memcmp(image + GT_SITE, GT_SITE_ORIG, 8), "the rows go in before the tab's call");
    f.rows_in = 1;
    return f.rows_rc;
}
static int f_rows_off(void *c) { (void)c; if (f.off_rc) return f.off_rc; f.rows_in = 0; return 0; }

static const struct hxb_ops OPS = {NULL, f_rd, f_wr, f_quiet, f_rows, f_rows_off};
static const struct hx_range MAPS[] = {{BASE, IMAGE}};
static struct hxb_in in;
static struct hxb_tx tx;

static void put64(uint32_t rva, uint64_t v) { memcpy(image + rva, &v, 8); }
static void fresh(void) {
    static const uint32_t dirty[][2] = {{GX_SITE, 64}, {GT_SITE, 64}, {GT_BLOCK, GT_BLOCK_LEN}, {0x51d207e, 16},
        {0x52bf070, 16}, {0x52e964a, 16}, {0x151bf2c, 16}, {HX_VP_NAMES, 0x140}, {HX_RADIO_CAPTURE, 16},
        {HX_RADIO_HANDOFF, 16}, {0xe7c7000, 0x1000}, {GXS, 0x400}, {GX_VT, 24}};
    for (size_t i = 0; i < sizeof dirty / sizeof *dirty; ++i) memset(image + dirty[i][0], 0, dirty[i][1]);
    memcpy(image + GX_SITE, GX_SITE_ORIG, 8);
    memcpy(image + GT_SITE, GT_SITE_ORIG, 8);
    memcpy(image + GT_BLOCK, GT_BLOCK_ORIG, GT_BLOCK_LEN);
    put64(GX_VT, BASE + GX_VT_FIRST);
    put64(GX_VT + 16, BASE + GX_VT_TEXT);
    for (int i = 0; i < 4; ++i) memcpy(image + HXB_VI[i].va, HXB_VI[i].orig, HXB_VI[i].len);
    box = (struct hxs_mailbox)HXS_INIT;
    hxs_open(&box);
    box.self = BOX;
    memset(&f, 0, sizeof f);
    f.quiet = 1;
    in = (struct hxb_in){.enabled = 1, .exclusive = 1, .base = BASE, .mailbox = BOX, .module = {BOX, sizeof box}, .gx_stub = BASE + GXS,
        .gt_stub = BASE + GTS, .pad = 0, .desc = {1, 2, 0, 4}, .maps = MAPS, .nmaps = 1};
}
static uint8_t *snap;
static void keep(void) { /* only the pages the test touches */
    static const uint32_t pg[] = {0x151b000, 0x1f6b000, 0x51d2000, 0x52bf000, 0x52e9000, 0x8f69000, 0x8f6a000, 0x8f6b000, 0xa3b7000, 0xe7c7000, 0xe802000};
    for (size_t i = 0; i < sizeof pg / sizeof *pg; ++i) memcpy(snap + i * 4096, image + pg[i], 4096);
}
static int same(void) {
    static const uint32_t pg[] = {0x151b000, 0x1f6b000, 0x51d2000, 0x52bf000, 0x52e9000, 0x8f69000, 0x8f6a000, 0x8f6b000, 0xa3b7000, 0xe7c7000, 0xe802000};
    for (size_t i = 0; i < sizeof pg / sizeof *pg; ++i) if (memcmp(snap + i * 4096, image + pg[i], 4096)) return 0;
    return 1;
}
/* refused for this reason, and the game untouched */
static void refused(enum hxb_reason want, const char *what) {
    keep();
    const enum hxb_reason got = hxb_install(&OPS, &in, &tx);
    CHECK(got == want, "%s: reason %d (%s), wanted %d", what, got, HXB_WHY[got], want);
    CHECK(!f.game_wrs && same() && !f.rows_in, "%s: the game was written", what);
    CHECK(box.grant == HXS_G_REFUSED && box.reason == (uint32_t)want, "%s: the module was not told (%u)", what, box.grant);
    CHECK(!tx.live && hxb_all(box.block, sizeof box.block, 0), "%s: the block", what);
}
static void jump(uint32_t at_, uint32_t to) {
    int32_t d = (int32_t)(to - (at_ + 5));
    image[at_] = 0xe9;
    memcpy(image + at_ + 1, &d, 4);
}
static void vi_gx(void) { jump(GX_SITE, HX_VP_NAMES); memset(image + GX_SITE + 5, 0x90, 3); }

static void t_dormant(void) {
    fresh();
    in.enabled = 0;
    struct hxs_mailbox was = box;
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OFF && !f.rds && !f.wrs && !f.quiet_n && !memcmp(&was, &box, sizeof box),
          "off: not one access");
    CHECK(!hxb_revoke(&OPS, &tx) && !f.wrs, "nothing to take back");
    _Static_assert(HX_EBOOT_BSS_BYTES == 0, "no eboot .bss");
    fresh(); /* a mailbox inside the game's image is refused before any access */
    in.mailbox = BASE + 0xe7c6000;
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_ARG && !f.rds && !f.wrs, "a mailbox in the eboot");
}
static void change_self(void) { box.self ^= 64; }
static void change_grant(void) { box.grant = HXS_G_REFUSED; }
static void change_block(void) { box.block[90] = 1; }
static void change_identity(void) { box.version++; }
static void change_bounds(void) { in.module.size--; }
static void t_ownership(void) {
    for (int i = 0; i < 3; ++i) {
        fresh();
        CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "install");
        if (i == 0) image[GX_SITE + 6] ^= 1;
        if (i == 1) image[GX_SITE + 2] = GX_SITE_ORIG[2];
        if (i == 2) box.block[0] = 0x77;
        uint8_t gx[8];
        memcpy(gx, image + GX_SITE, 8);
        CHECK(!hxb_revoke(&OPS, &tx) && tx.residue && !memcmp(gx, image + GX_SITE, 8) &&
              (i != 2 || box.block[0] == 0x77), "ownership attack %d", i);
    }
    // A failed step permits a contiguous prefix only, never arbitrary byte mixtures.
    fresh();
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "partial prefix setup");
    const struct hxb_span gx = hxb_step(&tx, HXB_S_GX);
    uint8_t *site = image + GX_SITE;
    site[2] = gx.before[2];
    CHECK(!hxb_undo_span(&OPS, gx, 1, 1), "non-prefix rejected on failed step");
    memcpy(site + 2, gx.before + 2, 6);
    site[6] ^= 1;
    CHECK(!hxb_undo_span(&OPS, gx, 1, 1), "partial step checks untouched tail");
    site[6] ^= 1;
    CHECK(hxb_undo_span(&OPS, gx, 1, 1) && !memcmp(site, gx.before, 8), "owned prefix accepted");
    fresh();
    f.observe = 1;
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_WRITE && f.observed && tx.live &&
          box.grant == HXS_G_REVOKED && box.block[0] == 1 && f.rows_in && image[GX_SITE] == 0xe9,
          "ambiguous READY must keep everything reachable");
    CHECK(!hxb_revoke(&OPS, &tx) && tx.live && f.rows_in, "waiting for fallback");
    box.decision = 1;
    CHECK(hxb_revoke(&OPS, &tx) && !f.rows_in && !box.block[0] && image[GXS] == 0x9c, "BASE acknowledged");
    fresh();
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "notify fault setup");
    f.fail_wr = f.wrs + 1;
    CHECK(!hxb_revoke(&OPS, &tx) && tx.live && box.grant == HXS_G_READY && f.rows_in && box.block[0],
          "no teardown on failed notification");
    CHECK(hxb_revoke(&OPS, &tx), "notify retry");
    fresh();
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "foreign control setup");
    box.grant = 0x77;
    CHECK(!hxb_revoke(&OPS, &tx) && tx.residue && box.grant == 0x77 && f.rows_in && box.block[0],
          "foreign grant left intact");
    fresh(); in.module.size--;
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_ARG && !f.wrs, "truncated module");
    fresh(); in.gx_stub = BOX + 64;
    refused(HXB_PLACE, "mailbox reserved");
    void (*changes[])(void) = {change_self, change_grant, change_block, change_identity, change_bounds};
    for (unsigned i = 0; i < sizeof changes / sizeof *changes; ++i) {
        fresh(); f.evil_rd = 2; f.evil = changes[i];
        CHECK(hxb_install(&OPS, &in, &tx) == HXB_MAILBOX && !f.wrs, "mailbox changed %u", i);
    }
}
static void t_install(void) {
    fresh();
    keep();
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "%s", HXB_WHY[tx.reason]);
    const struct hx_block *b = (const struct hx_block *)box.block;
    CHECK(box.grant == HXS_G_READY && b->ready == 1 && tx.live && f.rows_in && !tx.residue, "installed");
    CHECK(image[GX_SITE] == 0xe9 && !memcmp(image + GX_SITE + 5, GX_SITE_ORIG + 5, 3) && image[GT_SITE] == 0xe8, "the sites");
    CHECK(b->row_count == HXS_ROWS && !strcmp(b->strings, "HelixFX"), "the block");
    static struct hx_block text;
    memcpy(&text, b, sizeof text);
    static uint8_t stubs[0x100 + HX_GT_MAX];
    memcpy(stubs, image + GXS, sizeof stubs);
    CHECK(hxb_revoke(&OPS, &tx) == 1 && box.grant == HXS_G_REVOKED && !f.rows_in, "taken back");
    CHECK(!memcmp(image + GX_SITE, GX_SITE_ORIG, 8) && !memcmp(image + GT_SITE, GT_SITE_ORIG, 8), "the sites are back");
    text.ready = 0;
    CHECK(!memcmp(&text, b, sizeof text) && !memcmp(stubs, image + GXS, sizeof stubs), "labels and stubs are never freed");
    CHECK(!hxb_revoke(&OPS, &tx), "once");
    /* a second install over a used mailbox: no */
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_MAILBOX && box.grant == HXS_G_REVOKED, "an answered mailbox");

    fresh(); /* taken back while a thread may be in the code: the labels go quiet, no code is written */
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "again");
    f.quiet = 0, f.game_wrs = 0;
    CHECK(!hxb_revoke(&OPS, &tx) && !f.game_wrs && box.grant == HXS_G_REVOKED && !b->ready, "not quiet");
    fresh(); /* VI-Patch took GX after us: its jump stays, the tab's call goes */
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "again");
    vi_gx();
    uint8_t vi[8];
    memcpy(vi, image + GX_SITE, 8);
    CHECK(!hxb_revoke(&OPS, &tx) && tx.residue && !memcmp(vi, image + GX_SITE, 8) &&
          !memcmp(image + GT_SITE, GT_SITE_ORIG, 8) && image[GXS] == 0x9c, "a later owner's jump is not undone");
}
static void t_coexist(void) {
    char what[64];
    fresh(); vi_gx(); refused(HXB_VIPATCH, "VI-Patch at GX");
    fresh(); jump(GX_SITE, HX_RADIO_CAPTURE); refused(HXB_VIPATCH, "radio capture at GX");
    fresh(); jump(GX_SITE, HX_RADIO_HANDOFF); refused(HXB_VIPATCH, "radio handoff at GX");
    fresh(); jump(GX_SITE, 0x8f69800); refused(HXB_FOREIGN, "an unknown jump at GX");
    fresh(); image[GX_SITE] = 0xeb; refused(HXB_FOREIGN, "a short jump at GX");
    for (int i = 0; i < 8; ++i) { fresh(); image[GX_SITE + i] ^= 1; snprintf(what, sizeof what, "GX byte %d", i); refused(HXB_FOREIGN, what); }
    for (int i = 0; i < 8; ++i) { fresh(); image[GT_SITE + i] ^= 1; snprintf(what, sizeof what, "GT byte %d", i); refused(HXB_FOREIGN, what); }
    for (unsigned i = 0; i < GT_BLOCK_LEN; ++i) { fresh(); image[GT_BLOCK + i] ^= 1; refused(HXB_FOREIGN, "a byte of the tab's block"); }
    fresh(); image[GX_VT] ^= 1; refused(HXB_FOREIGN, "the text class");
    fresh(); image[GX_VT + 16] ^= 1; refused(HXB_FOREIGN, "the text class's third word");
    for (int s = 0; s < 4; ++s) for (unsigned i = 0; i < HXB_VI[s].len; ++i) {
        fresh(); image[HXB_VI[s].va + i] ^= 0x40; refused(HXB_VIPATCH, "one of VI-Patch's sites"); }
    fresh(); image[HX_VP_NAMES + 0x13f] = 1; refused(HXB_VIPATCH, "VI-Patch's names");
    static const uint32_t radio[] = {0xe7c7010, 0xe7c7013, 0xe7c7180, 0xe7c71bf, 0xe7c71ff, 0xe7c7210, 0xe7c7218, 0xe7c721f, 0xe802300, 0xe802304, 0x8f6ae70, 0x8f6ae74};
    for (size_t i = 0; i < sizeof radio / sizeof *radio; ++i) {
        fresh(); image[radio[i]] = 1; snprintf(what, sizeof what, "Custom radio at %#x", radio[i]); refused(HXB_RADIO, what); }
    /* a place that is not empty, taken by another line, or forbidden */
    fresh(); image[GXS + HX_GX_MAX - 1] = 0x90; refused(HXB_PLACE, "the GX stub's place");
    fresh(); image[GTS] = 0x90; refused(HXB_PLACE, "the GT stub's place");
    const struct hx_range taken = {BASE + GTS + 4, 1};
    fresh(); in.taken = &taken, in.ntaken = 1; refused(HXB_PLACE, "a reserved byte");
    fresh(); in.gt_stub = BASE + HX_VP_NAMES; refused(HXB_PLACE, "VI-Patch's own range");
    fresh(); in.gt_stub = in.gx_stub; refused(HXB_PLACE, "both stubs in one place");
    fresh(); in.nmaps = 0; refused(HXB_PLACE, "no map");
    /* the evidence: any of it missing is no */
    fresh(); in.exclusive = 0; refused(HXB_NO_EXCLUSIVE, "not exclusive");
    fresh(); f.quiet = 0; refused(HXB_NO_QUIET, "not quiet");
    fresh(); f.quiet = -1; refused(HXB_NO_QUIET, "quiet not known");
    fresh(); f.unquiet_at = 2; refused(HXB_NO_QUIET, "a thread came while building");
    for (int k = 0; k < 3; ++k) {
        struct hxb_ops o = OPS;
        if (k == 0) o.rows = NULL;
        if (k == 1) o.rows_off = NULL;
        if (k == 2) o.quiet = NULL;
        fresh(); keep();
        CHECK(hxb_install(&o, &in, &tx) == (k == 2 ? HXB_NO_QUIET : HXB_NO_ROWS) && !f.game_wrs && same() &&
              box.grant == HXS_G_REFUSED, "evidence %d not there", k);
    }
    fresh(); in.desc.page = 0; refused(HXB_BUILD, "no page id");
}
static void t_mailbox_header(void) {
    for (int k = 0; k < 10; ++k) {
        fresh();
        switch (k) {
        case 0: box.magic0 ^= 1; break;
        case 1: box.magic1 ^= 1; break;
        case 2: box.version--; break;
        case 3: box.length -= 64; break;
        case 4: box.rows--; break;
        case 5: box.block_off += 64; break;
        case 6: box.block_len--; break;
        case 7: box.self = 0; break;      /* not opened by its module yet */
        case 8: box.self += 0x1000; break; /* a copy, or the last launch's */
        default: box.block[HX_MODULE_BYTES - 1] = 1; break;
        }
        struct hxs_mailbox was = box;
        CHECK(hxb_install(&OPS, &in, &tx) == HXB_MAILBOX && !f.wrs && !memcmp(&was, &box, sizeof box), "stale mailbox %d", k);
    }
    for (uint32_t g = HXS_G_READY; g <= HXS_G_REVOKED; ++g) {
        fresh(); box.grant = g;
        CHECK(hxb_install(&OPS, &in, &tx) == HXB_MAILBOX && !f.wrs && box.grant == g, "answered already (%u)", g);
    }
}
/* every single read and write fails once */
static void t_failures(void) {
    fresh();
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_OK, "the clean run");
    const int rds = f.rds, wrs = f.wrs;
    for (int k = 1; k <= rds; ++k) {
        fresh(); keep(); f.fail_rd = k;
        const enum hxb_reason r = hxb_install(&OPS, &in, &tx);
        CHECK(r != HXB_OK && !tx.live && box.grant != HXS_G_READY, "read %d", k);
        CHECK((same() || box.grant == HXS_G_REVOKED) && !f.rows_in && !((struct hx_block *)box.block)->ready, "read %d of %d: the game is back (%s)", k, rds, HXB_WHY[r]);
    }
    for (int partial = 0; partial < 2; ++partial)
        for (int k = 1; k <= wrs; ++k) {
            fresh(); keep(); f.fail_wr = k, f.partial = partial;
            const enum hxb_reason r = hxb_install(&OPS, &in, &tx);
            CHECK(r != HXB_OK && !tx.live && box.grant != HXS_G_READY, "write %d", k);
            CHECK((same() || box.grant == HXS_G_REVOKED) && !f.rows_in && !((struct hx_block *)box.block)->ready, "write %d of %d: the game is back (%s)", k, wrs, HXB_WHY[r]);
        }
    fresh(); keep(); f.rows_rc = -1;
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_ROW_CALL && same() && !f.rows_in, "the row call");
    fresh(); f.rows_rc = -1, f.off_rc = -1; /* the rows cannot be taken out: what they point at stays */
    CHECK(hxb_install(&OPS, &in, &tx) == HXB_ROW_CALL && tx.residue && image[GXS] == 0x9c && box.grant == HXS_G_NONE &&
          !memcmp(image + GT_SITE, GT_SITE_ORIG, 8) && !((struct hx_block *)box.block)->ready, "rows that stay keep their text");
    /* VI-Patch arrives before read k: its jump is never overwritten, and there is no READY unless it came after it */
    for (int k = 1; k <= rds; ++k) {
        fresh(); f.evil = vi_gx, f.evil_rd = k;
        const enum hxb_reason r = hxb_install(&OPS, &in, &tx);
        uint8_t want[8] = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        const int32_t d = (int32_t)(HX_VP_NAMES - (GX_SITE + 5));
        memcpy(want + 1, &d, 4);
        CHECK(!memcmp(image + GX_SITE, want, 8), "VI-Patch at read %d of %d: its jump is gone (%s)", k, rds, HXB_WHY[r]);
        CHECK(!memcmp(image + GT_SITE, GT_SITE_ORIG, 8) || r == HXB_OK, "VI-Patch at read %d: the tab's call", k);
    }
    printf("transaction: %d reads, %d writes, each failed once\n", rds, wrs);
}

/* the tab's side and the module's worker, every choice of every row */
static void t_mailbox(void) {
    struct hxs_worker w;
    struct hxs_request r;
    struct hxs_status s;
    uint32_t value[HXS_ROWS] = {0}, avail[HXS_ROWS];
    fresh();
    hxs_worker_init(&w);
    for (int i = 0; i < HXS_ROWS; ++i) avail[i] = (1u << HXS_COUNT[i]) - 1u;
    hxs_publish(&box, &w, value, avail);
    CHECK(!hxs_collect(&box, &w, 0, 0, &r), "nothing edited");
    uint32_t id = 0;
    unsigned trips = 0;
    for (int i = 0; i < HXS_ROWS; ++i)
        for (uint32_t k = 1; k <= HXS_COUNT[i]; ++k) {
            const uint32_t v = k % HXS_COUNT[i];
            __atomic_store_n(&box.slot[i], v, __ATOMIC_RELEASE); /* the game's row */
            CHECK(hxs_collect(&box, &w, 1, 0, &r) && r.rows == 1u << i && r.value[i] == v && r.id == ++id, "row %d choice %u", i, v);
            CHECK(hxs_status_read(&box, &s) && s.result == HXS_R_PENDING && s.request_id == id && s.applied_id == id - 1, "pending");
            value[i] = v; /* the menu took it */
            hxs_finish(&box, &w, &r, value, avail);
            CHECK(hxs_status_read(&box, &s) && s.result == HXS_R_APPLIED && s.applied_id == id && s.applied[i] == v && box.slot[i] == v, "applied");
            CHECK(!hxs_collect(&box, &w, 2, 0, &r), "its own answer is no edit");
            ++trips;
        }
    CHECK(trips == 8 + 3 + 2 + 7 + 7 + 4 + 2 + 5 + 6 + 4 + 4 + 2 + 2, "%u trips", trips);
    /* module -> tab */
    value[HXS_SHARPNESS] = 3;
    hxs_publish(&box, &w, value, avail);
    CHECK(box.slot[HXS_SHARPNESS] == 3 && !hxs_collect(&box, &w, 3, 0, &r), "the overlay's change shows in the tab");
    /* an edit wins over a publish on its way */
    box.slot[HXS_SHARPNESS] = 1;
    value[HXS_SHARPNESS] = 2;
    hxs_publish(&box, &w, value, avail);
    CHECK(box.slot[HXS_SHARPNESS] == 1 && hxs_collect(&box, &w, 4, 0, &r) && r.value[HXS_SHARPNESS] == 1, "the edit is kept");
    /* the menu's rules changed it: the tab shows what applies */
    hxs_finish(&box, &w, &r, value, avail);
    CHECK(box.slot[HXS_SHARPNESS] == 2 && hxs_status_read(&box, &s) && s.result == HXS_R_ADJUSTED, "adjusted");
    /* not available, or no choice at all: put back */
    avail[HXS_FINISH_E] &= ~(1u << 5);
    hxs_publish(&box, &w, value, avail);
    static const uint32_t bad[] = {5, 7, 31, 32, 0x7fffffff, HXS_OTHER};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        box.slot[HXS_FINISH_E] = bad[i];
        CHECK(!hxs_collect(&box, &w, 5, 0, &r) && box.slot[HXS_FINISH_E] == value[HXS_FINISH_E], "bad choice %#x", bad[i]);
        CHECK(hxs_status_read(&box, &s) && s.result == HXS_R_REFUSED && s.refused_rows == 1u << HXS_FINISH_E &&
              s.applied_id == s.request_id, "refused");
    }
    /* stepping through a row is one request, once it stands still */
    const uint32_t before = box.status.request_id;
    for (uint32_t k = 0; k < 7; ++k) {
        box.slot[HXS_UPSCALER] = k + 1;
        CHECK(!hxs_collect(&box, &w, 100 + 10 * k, 30, &r), "still moving");
    }
    box.slot[HXS_MODE] = 5;
    CHECK(!hxs_collect(&box, &w, 165, 30, &r) && !hxs_collect(&box, &w, 194, 30, &r) && hxs_collect(&box, &w, 195, 30, &r) &&
          r.id == before + 1 && r.rows == (1u << HXS_UPSCALER | 1u << HXS_MODE) && r.value[HXS_UPSCALER] == 7, "one request");
    /* the tables: what a build does not have */
    static const int8_t t[4] = {2, -1, 0, 5};
    CHECK(hxs_to_menu(t, 4, 0) == 2 && hxs_to_menu(t, 4, 1) == -1 && hxs_to_menu(t, 4, 4) == -1 && hxs_to_native(t, 4, 5) == 3 &&
          hxs_to_native(t, 4, -1) == HXS_OTHER && hxs_to_native(t, 4, 1) == HXS_OTHER, "tables");
}
static int stop_reading;
static void *reader(void *arg) {
    unsigned long *n = (unsigned long *)arg;
    while (!__atomic_load_n(&stop_reading, __ATOMIC_ACQUIRE)) {
        struct hxs_status s;
        if (!hxs_status_read(&box, &s)) continue;
        for (int i = 0; i < HXS_MAX_ROWS; ++i)
            if (s.applied[i] != s.request_id || s.requested[i] != s.request_id) { *n = ~0ul; return NULL; }
        ++*n;
    }
    return NULL;
}
static void t_seqlock(void) {
    fresh();
    pthread_t th;
    unsigned long n = 0;
    CHECK(!pthread_create(&th, NULL, reader, &n), "thread");
    struct hxs_status s = {0};
    for (uint32_t k = 1; k <= 200000; ++k) {
        s.request_id = k;
        for (int i = 0; i < HXS_MAX_ROWS; ++i) s.applied[i] = s.requested[i] = k;
        hxs_status_write(&box, &s);
    }
    __atomic_store_n(&stop_reading, 1, __ATOMIC_RELEASE);
    pthread_join(th, NULL);
    CHECK(n != ~0ul, "a torn status");
}

int main(void) {
    image = mmap(NULL, IMAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    snap = malloc(11 * 4096);
    CHECK(image != MAP_FAILED && snap, "memory");
    t_dormant();
    t_ownership();
    t_install();
    t_coexist();
    t_mailbox_header();
    t_failures();
    t_mailbox();
    t_seqlock();
    free(snap);
    munmap(image, IMAGE);
    printf("PASS hxtab_bridge: %lu checks (mailbox %zu bytes, eboot .bss 0)\n", checks, sizeof box);
    return 0;
}
