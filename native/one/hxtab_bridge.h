/* SPDX-License-Identifier: GPL-3.0-only
 * v1.5b, opt-in: puts the HelixFX tab (hxtab_build.h) into the stopped game as one transaction, and answers the
 * module's mailbox (../m3b3/hxtab_sync.h). Pure: every read, write and piece of evidence comes through struct hxb_ops,
 * so the host test runs the same code against a fake game.
 *
 * Order: the mailbox's identity -> every preimage and the coexistence rules -> the evidence -> the place -> everything
 * built privately -> all of it read again -> block (ready 0), stubs, GX, rows, GT -> read back -> block.ready -> the
 * grant, last. A failure undoes the finished steps backwards, each only while its bytes are still ours or the
 * original's; a byte of somebody else's stops the undo and everything a jump could still reach stays where it is.
 *
 * VI-Patch keeps what it has: its jump at GX, any of its other sites, its Custom radio code or state, or any unknown
 * byte means no tab and no write outside the mailbox. */
#pragma once
#include "hxtab_build.h"
#if __has_include("hxtab_sync.h")
#include "hxtab_sync.h"
#else
#include "../m3b3/hxtab_sync.h"
#endif

_Static_assert((int)HXS_BLOCK_BYTES == (int)HX_MODULE_BYTES, "the mailbox holds the block");
_Static_assert((int)HXS_ROWS == (int)HX_ROWS, "the mailbox has the tab's rows");

enum hxb_reason {
    HXB_OK, HXB_OFF, HXB_ARG, HXB_READ, HXB_MAILBOX, HXB_VIPATCH, HXB_RADIO, HXB_FOREIGN, HXB_NO_EXCLUSIVE,
    HXB_NO_QUIET, HXB_NO_ROWS, HXB_PLACE, HXB_BUILD, HXB_MOVED, HXB_WRITE, HXB_VERIFY, HXB_ROW_CALL, HXB_REASONS
};
static const char *const HXB_WHY[HXB_REASONS] = {
    "installed", "off", "bad arguments", "the game's memory cannot be read",
    "the module's mailbox is not this version's (stale or copied)", "VI-Patch's code (or other code in its places) is in the game",
    "VI-Patch's Custom radio is in use", "the game's bytes differ (another build or another patch)",
    "no proof that nobody else patches the game at the same time", "no proof that no game thread is at the sites",
    "no known way to add rows to the game's Settings page", "no empty place in reach for the code",
    "the labels or the code could not be built", "the game's bytes changed meanwhile", "a write failed",
    "a write did not read back", "the row call failed"
};

struct hxb_ops {
    void *ctx;
    int (*rd)(void *ctx, uint64_t va, void *dst, size_t n);       /* 0: all of it */
    int (*wr)(void *ctx, uint64_t va, const void *src, size_t n); /* 0: all of it */
    int (*quiet)(void *ctx);    /* 1: the game is stopped, no thread in the sites or the stubs. NULL: cannot tell */
    int (*rows)(void *ctx, uint64_t block, uint64_t slots);       /* 0: the rows are in. NULL: not known how */
    int (*rows_off)(void *ctx); /* 0: they are out again */
};
struct hxb_in {
    int enabled;   /* /data/ps5-fg-native-tab */
    int exclusive; /* 1: nobody else (VI-Patch's payload) can write the game's code until it is over */
    uint64_t base, mailbox;
    struct hx_range module;
    uint64_t gx_stub, gt_stub; /* HX_GX_MAX and HX_GT_MAX bytes of padding */
    uint8_t pad;               /* what padding holds here: 0x00 or 0xcc */
    struct hx_descriptor desc;
    const struct hx_range *maps, *taken;
    size_t nmaps, ntaken;
};

enum { HXB_S_BLOCK, HXB_S_GX_STUB, HXB_S_GT_STUB, HXB_S_GX, HXB_S_ROWS, HXB_S_GT, HXB_STEPS };
/* everything read before the first write, compared again right before it */
struct hxb_seen {
    struct hx_sites sites;
    uint8_t tab[GT_BLOCK_LEN];
    uint64_t vt[3];
    uint8_t vi[4][7];
    uint8_t vp_names[0x140], radio_code[5], radio_hand[5];
    uint8_t radio_state[4 + 0x80 + 4 + 8];
    uint8_t gx_room[HX_GX_MAX], gt_room[HX_GT_MAX];
};
struct hxb_tx {
    struct hxb_seen seen, again;
    struct hx_block block, block_was;
    struct hx_plan plan;
    uint8_t gx_code[HX_GX_MAX], gt_code[HX_GT_MAX];
    uint64_t base, mailbox, gx_stub, gt_stub;
    unsigned begun; /* a bit a step whose write was started */
    unsigned short_step; /* step + 1 only when wr itself failed */
    int ready_attempt, publishing, revoking, notified;
    int live;       /* the grant is out */
    int residue;    /* the undo met foreign bytes or a failed write: what is still reachable was left in place */
    enum hxb_reason reason;
};

/* VI-Patch 1.9.5's other sites, as the shipped game has them */
static const struct { uint32_t va, len; uint8_t orig[7]; } HXB_VI[4] = {
    {0x51d207eu, 7, {0x49, 0x8b, 0x45, 0x00, 0x4c, 0x89, 0xef}},
    {0x52bf070u, 5, {0xe8, 0xcb, 0x39, 0x98, 0x03}},
    {0x52e964au, 2, {0xb1, 0x02}},
    {0x151bf2cu, 6, {0x0f, 0x84, 0x03, 0x09, 0x00, 0x00}},
};

static inline int hxb_all(const void *p, size_t n, uint8_t v) {
    const uint8_t *b = (const uint8_t *)p;
    while (n) if (b[--n] != v) return 0;
    return 1;
}

static inline int hxb_see(const struct hxb_ops *o, const struct hxb_in *in, struct hxb_seen *s) {
    memset(s, 0, sizeof *s);
    int bad = 0;
#define HXB_RD(rva, dst, n) (bad |= o->rd(o->ctx, in->base + (rva), (dst), (n)) != 0)
    HXB_RD(GX_SITE, s->sites.gx, 8);
    HXB_RD(GT_SITE, s->sites.gt, 8);
    HXB_RD(GT_BLOCK, s->tab, sizeof s->tab);
    HXB_RD(GX_VT, s->vt, sizeof s->vt);
    for (int i = 0; i < 4; ++i) HXB_RD(HXB_VI[i].va, s->vi[i], HXB_VI[i].len);
    HXB_RD(HX_VP_NAMES, s->vp_names, sizeof s->vp_names);
    HXB_RD(HX_RADIO_CAPTURE, s->radio_code, 5);
    HXB_RD(HX_RADIO_HANDOFF, s->radio_hand, 5);
    HXB_RD(0xe7c7010u, s->radio_state, 4);
    HXB_RD(0xe7c7180u, s->radio_state + 4, 0x80);
    HXB_RD(0xe7c7210u, s->radio_state + 0x84, 4);
    HXB_RD(0xe7c7218u, s->radio_state + 0x88, 8);
#undef HXB_RD
    return bad ? 0 : 1;
}

/* may a tab go in beside what is there? */
static inline enum hxb_reason hxb_admit(const struct hxb_in *in, const struct hxb_seen *s) {
    const struct hx_route r = hxtab_gx_classify(in->base + GX_SITE, s->sites.gx, in->gx_stub, NULL, 0);
    if (r.kind == HX_GX_DORMANT) return HXB_VIPATCH;
    if (r.kind != HX_GX_ORIG) return HXB_FOREIGN;
    if (!hxb_all(s->radio_state, sizeof s->radio_state, 0) || !hxb_all(s->radio_code, 5, 0) ||
        (!hxb_all(s->radio_hand, 5, 0) && !hxb_all(s->radio_hand, 5, in->pad)))
        return HXB_RADIO;
    if (!hxb_all(s->vp_names, sizeof s->vp_names, 0) && !hxb_all(s->vp_names, sizeof s->vp_names, in->pad))
        return HXB_VIPATCH;
    for (int i = 0; i < 4; ++i)
        if (memcmp(s->vi[i], HXB_VI[i].orig, HXB_VI[i].len)) return HXB_VIPATCH;
    if (memcmp(s->sites.gt, GT_SITE_ORIG, 8) || memcmp(s->tab, GT_BLOCK_ORIG, GT_BLOCK_LEN) ||
        s->vt[0] != in->base + GX_VT_FIRST || s->vt[2] != in->base + GX_VT_TEXT)
        return HXB_FOREIGN;
    return HXB_OK;
}

static inline int hxb_verify(const struct hxb_ops *o, uint64_t va, const void *src, size_t n) {
    uint8_t back[256];

    for (size_t at = 0; at < n;) {
        const size_t k = n - at < sizeof back ? n - at : sizeof back;
        if (o->rd(o->ctx, va + at, back, k) || memcmp(back, (const uint8_t *)src + at, k)) return 0;
        at += k;
    }
    return 1;
}

static inline int hxb_put(const struct hxb_ops *o, uint64_t va, const void *src, size_t n) {
    return !o->wr(o->ctx, va, src, n) && hxb_verify(o, va, src, n);
}

static inline int hxb_bounds(const struct hxb_in *in) {
    const struct hx_range m = in->module;
    return hx_valid(m.va, m.size) && in->mailbox >= m.va && m.size >= sizeof(struct hxs_mailbox) &&
           in->mailbox - m.va <= m.size - sizeof(struct hxs_mailbox);
}

static inline int hxb_open(const struct hxb_ops *o, uint64_t va, int empty) {
    static struct hxs_mailbox m;
    return !o->rd(o->ctx, va, &m, sizeof m) && hxs_header_ok(&m, va) &&
           m.grant == HXS_G_NONE && !m.reason && (!empty || hxb_all(m.block, sizeof m.block, 0));
}

/* the answer goes into the mailbox only, and only over an open one */
static inline int hxb_answer(const struct hxb_ops *o, uint64_t mailbox, uint32_t grant, uint32_t reason) {
    return hxb_put(o, mailbox + offsetof(struct hxs_mailbox, reason), &reason, 4) &&
           hxb_put(o, mailbox + offsetof(struct hxs_mailbox, grant), &grant, 4);
}

struct hxb_span { uint64_t va; const uint8_t *before, *after; size_t n; };
static inline struct hxb_span hxb_step(const struct hxb_tx *t, int step) {
    switch (step) {
    case HXB_S_BLOCK:
        return (struct hxb_span){t->mailbox + offsetof(struct hxs_mailbox, block), (const uint8_t *)&t->block_was,
                                 (const uint8_t *)&t->block, sizeof t->block};
    case HXB_S_GX_STUB: return (struct hxb_span){t->gx_stub, t->seen.gx_room, t->gx_code, HX_GX_MAX};
    case HXB_S_GT_STUB: return (struct hxb_span){t->gt_stub, t->seen.gt_room, t->gt_code, HX_GT_MAX};
    case HXB_S_GX: return (struct hxb_span){t->base + GX_SITE, t->plan.before.gx, t->plan.after.gx, 5};
    case HXB_S_GT: return (struct hxb_span){t->base + GT_SITE, t->plan.before.gt, t->plan.after.gt, 8};
    default: return (struct hxb_span){0, NULL, NULL, 0};
    }
}

/* A failed wr may have copied one contiguous prefix, including zero bytes.
 * A successful wr owns only the exact postimage, even if its readback failed.
 * GX owns five bytes but the three untouched instruction bytes must match too. */
static inline int hxb_undo_span(const struct hxb_ops *o, struct hxb_span s, int partial, int gx) {
    static uint8_t now[HX_MODULE_BYTES];
    const size_t n = gx ? 8 : s.n;
    if (o->rd(o->ctx, s.va, now, n)) return 0;
    size_t prefix = 0;
    while (prefix < s.n && now[prefix] == s.after[prefix]) ++prefix;
    if ((!partial && prefix != s.n) || memcmp(now + prefix, s.before + prefix, n - prefix)) return 0;
    return !memcmp(now, s.before, s.n) || hxb_put(o, s.va, s.before, s.n);
}

static inline int hxb_disable(const struct hxb_ops *o, struct hxb_tx *t) {
    const uint64_t va = t->mailbox + offsetof(struct hxs_mailbox, block);
    uint32_t ready, off = 0;
    if (o->rd(o->ctx, va, &ready, 4) ||
        (ready != t->block.ready && !(t->ready_attempt && ready == 0)) ||
        (ready && !hxb_put(o, va, &off, 4))) {
        t->residue = 1;
        return 0;
    }
    t->block.ready = 0;
    return 1;
}

/* with the game stopped. keep: threads may have been in our code or hold a label - only the sites go back */
static inline int hxb_undo(const struct hxb_ops *o, struct hxb_tx *t, int keep) {
    if ((t->begun & (1u << HXB_S_BLOCK)) && !hxb_disable(o, t)) return 0;
    for (int i = HXB_STEPS - 1; i >= 0; --i) {
        if (!(t->begun & (1u << i))) continue;
        if (i == HXB_S_ROWS) {
            if (!o->rows_off || o->rows_off(o->ctx)) { t->residue = 1; return 0; }
        } else if (keep && i < HXB_S_GX) {
            break; /* the stubs, the labels and the rows stay for the process's life */
        } else if (!hxb_undo_span(o, hxb_step(t, i), t->short_step == (unsigned)i + 1, i == HXB_S_GX)) {
            t->residue = 1;
            return 0;
        }
        t->begun &= ~(1u << i);
    }
    return !t->residue;
}

static inline enum hxb_reason hxb_fail(const struct hxb_ops *o, struct hxb_tx *t, enum hxb_reason why) {
    t->reason = why;
    if (t->begun) {
        // A changed mailbox owner or grant invalidates the whole rollback.
        if (!hxb_open(o, t->mailbox, 0)) {
            t->residue = 1;
            return why;
        }
        hxb_undo(o, t, 0);
    }
    if (!t->residue && hxb_open(o, t->mailbox, 1))
        hxb_answer(o, t->mailbox, HXS_G_REFUSED, (uint32_t)why);
    return why;
}

static inline int hxb_revoke(const struct hxb_ops *, struct hxb_tx *);

/* HXB_OK: the tab is in and the module has READY. t is kept by the caller for hxb_revoke */
static inline enum hxb_reason hxb_install(const struct hxb_ops *o, const struct hxb_in *in, struct hxb_tx *t) {
    if (!t || !in) return HXB_ARG;
    memset(t, 0, sizeof *t);
    if (!in->enabled) return t->reason = HXB_OFF; /* nothing read, nothing written */
    if (!o || !o->rd || !o->wr || !in->base || in->base > HX_LIMIT - HX_RADIO_CAPTURE - 5 ||
        !hx_valid(in->mailbox, sizeof(struct hxs_mailbox)) || in->mailbox % 64 || !hxb_bounds(in))
        return t->reason = HXB_ARG;
    /* 0 bytes of the game's image: the mailbox is the module's own memory */
    if (hx_overlap((struct hx_range){in->mailbox, sizeof(struct hxs_mailbox)},
                   (struct hx_range){in->base, HX_RADIO_CAPTURE + 5}))
        return t->reason = HXB_ARG;
    static struct hxs_mailbox m;
    if (o->rd(o->ctx, in->mailbox, &m, sizeof m)) return t->reason = HXB_READ;
    if (!hxs_header_ok(&m, in->mailbox) || m.grant != HXS_G_NONE || m.reason || !hxb_all(m.block, sizeof m.block, 0))
        return t->reason = HXB_MAILBOX; /* not one to answer */
    t->base = in->base, t->mailbox = in->mailbox, t->gx_stub = in->gx_stub, t->gt_stub = in->gt_stub;

    if (!hxb_see(o, in, &t->seen)) return hxb_fail(o, t, HXB_READ);
    enum hxb_reason why = hxb_admit(in, &t->seen);
    if (why) return hxb_fail(o, t, why);
    if (in->exclusive != 1) return hxb_fail(o, t, HXB_NO_EXCLUSIVE);
    if (!o->rows || !o->rows_off) return hxb_fail(o, t, HXB_NO_ROWS);
    if (!o->quiet || o->quiet(o->ctx) != 1) return hxb_fail(o, t, HXB_NO_QUIET);

    const struct hx_range reserved = {in->mailbox, sizeof m};
    if (hx_overlap(reserved, (struct hx_range){in->gx_stub, HX_GX_MAX}) ||
        hx_overlap(reserved, (struct hx_range){in->gt_stub, HX_GT_MAX}) ||
        !hx_valid(in->gx_stub, HX_GX_MAX) || !hx_valid(in->gt_stub, HX_GT_MAX) ||
        o->rd(o->ctx, in->gx_stub, t->seen.gx_room, HX_GX_MAX) ||
        o->rd(o->ctx, in->gt_stub, t->seen.gt_room, HX_GT_MAX) ||
        !hxb_all(t->seen.gx_room, HX_GX_MAX, in->pad) || !hxb_all(t->seen.gt_room, HX_GT_MAX, in->pad) ||
        hxtab_plan(&t->plan, &t->seen.sites, in->base, in->gx_stub, in->gt_stub, in->maps, in->nmaps, in->taken,
                   in->ntaken) != HX_STAGED)
        return hxb_fail(o, t, HXB_PLACE);

    const uint64_t block = in->mailbox + offsetof(struct hxs_mailbox, block);
    const struct hx_source src = {block, 0};
    const struct hx_route route = {HX_GX_ORIG, in->base + GX_SITE + 8};
    struct hx_descriptor desc = in->desc;
    memset(t->gx_code, in->pad, sizeof t->gx_code);
    memset(t->gt_code, in->pad, sizeof t->gt_code);
    if (!hxtab_block_init(&t->block, (struct hx_catalog){block, in->base + GX_VT, NULL, 0}))
        return hxb_fail(o, t, HXB_BUILD);
    for (int i = 0; i < HXS_ROWS; ++i)
        if (t->block.rows[i].count != HXS_COUNT[i]) return hxb_fail(o, t, HXB_BUILD);
    desc.title = t->block.title;
    if (!hxtab_gx_build(t->gx_code, in->gx_stub, src, route) ||
        !hxtab_gt_build(t->gt_code, in->base, in->gt_stub, src, desc))
        return hxb_fail(o, t, HXB_BUILD);

    /* everything once more: another payload may have been at work while this was built */
    if (o->quiet(o->ctx) != 1) return hxb_fail(o, t, HXB_NO_QUIET);
    if (!hxb_see(o, in, &t->again) || o->rd(o->ctx, in->gx_stub, t->again.gx_room, HX_GX_MAX) ||
        o->rd(o->ctx, in->gt_stub, t->again.gt_room, HX_GT_MAX))
        return hxb_fail(o, t, HXB_READ);
    if (memcmp(&t->seen, &t->again, sizeof t->seen)) return hxb_fail(o, t, HXB_MOVED);

    if (in->mailbox != t->mailbox || !hxb_bounds(in) || !hxb_open(o, t->mailbox, 1))
        return t->reason = HXB_MAILBOX;

    for (int i = 0; i < HXB_STEPS; ++i) {
        if (i == HXB_S_ROWS) {
            t->begun |= 1u << i;
            if (o->rows(o->ctx, block, in->mailbox + offsetof(struct hxs_mailbox, slot)))
                return hxb_fail(o, t, HXB_ROW_CALL);
            continue;
        }
        const struct hxb_span s = hxb_step(t, i);
        if (i == HXB_S_GX || i == HXB_S_GT) { /* the whole preimage, right before the write */
            uint8_t cur[8];
            if (o->rd(o->ctx, s.va, cur, 8)) return hxb_fail(o, t, HXB_READ);
            if (memcmp(cur, i == HXB_S_GX ? t->plan.before.gx : t->plan.before.gt, 8))
                return hxb_fail(o, t, HXB_MOVED);
        }
        t->begun |= 1u << i;
        if (o->wr(o->ctx, s.va, s.after, s.n)) {
            t->short_step = (unsigned)i + 1;
            return hxb_fail(o, t, HXB_WRITE);
        }
        if (!hxb_verify(o, s.va, s.after, s.n)) return hxb_fail(o, t, HXB_VERIFY);
    }
    struct hx_sites now;
    if (o->rd(o->ctx, in->base + GX_SITE, now.gx, 8) || o->rd(o->ctx, in->base + GT_SITE, now.gt, 8) ||
        memcmp(&now, &t->plan.after, sizeof now))
        return hxb_fail(o, t, HXB_VERIFY);
    // Neither a foreign control word nor a substituted block can be published.
    if (!hxb_verify(o, block, &t->block, sizeof t->block))
        return hxb_fail(o, t, HXB_VERIFY);
    const uint32_t one = 1;
    memcpy(&t->block.ready, &one, 4);
    if (o->wr(o->ctx, block, &one, 4)) {
        t->ready_attempt = 1;
        return hxb_fail(o, t, HXB_WRITE);
    }
    if (!hxb_verify(o, block, &one, 4) || !hxb_open(o, t->mailbox, 0))
        return hxb_fail(o, t, HXB_VERIFY);
    /* From the first grant store the worker may already have selected STRIP/ZERO.
     * Even a transport error cannot send us down the unpublished rollback path. */
    const uint32_t ready = HXS_G_READY;
    t->live = t->publishing = 1;
    if (!hxb_put(o, in->mailbox + offsetof(struct hxs_mailbox, grant), &ready, 4)) {
        hxb_revoke(o, t);
        return t->reason = HXB_WRITE;
    }
    t->publishing = 0;
    return t->reason = HXB_OK;
}

/* Retry while live. Never reclaim published storage. The module acknowledges
 * BASE (decision 1) only after switching back, including after a heap retry. */
static inline int hxb_revoke(const struct hxb_ops *o, struct hxb_tx *t) {
    if (!o || !t || !t->live || t->residue) return 0;
    static struct hxs_mailbox m;
    const uint32_t revoked = HXS_G_REVOKED;
    if (o->rd(o->ctx, t->mailbox, &m, sizeof m)) return 0;
    if (!hxs_header_ok(&m, t->mailbox) || m.reason ||
        !((!t->notified && m.grant == HXS_G_READY) || (t->publishing && m.grant == HXS_G_NONE) ||
          (t->revoking && m.grant == revoked))) {
        t->residue = 1;
        return 0;
    }
    t->revoking = 1;
    if (m.grant != revoked && !hxb_put(o, t->mailbox + offsetof(struct hxs_mailbox, grant), &revoked, 4))
        return 0;
    t->notified = 1;
    t->publishing = 0;
    if (o->rd(o->ctx, t->mailbox, &m, sizeof m)) return 0;
    if (!hxs_header_ok(&m, t->mailbox) || m.grant != revoked || m.reason) {
        t->residue = 1;
        return 0;
    }
    if (m.decision != 1) return 0;
    t->live = 0;
    if (!o->quiet || o->quiet(o->ctx) != 1) {
        hxb_disable(o, t);
        t->residue = 1;
        return 0;
    }
    return hxb_undo(o, t, 1);
}
