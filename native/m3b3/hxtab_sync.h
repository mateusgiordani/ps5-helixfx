// SPDX-License-Identifier: GPL-3.0-only
/* v1.5b: the control mailbox between the game's native Settings tab (hxtab_build.h, installed by native/one's
 * hxtab_bridge.h) and this module's menu values (hxtab_menu.inc). C11 and C++20: the payload, the module and the host
 * tests share it. No console code.
 *
 * It lives in the module's own data (no eboot .bss). Who writes what:
 *   module  magic .. block_len (constants), self (last, when it is ready to be found), decision, the status words
 *   loader  grant + reason, and the block's bytes (the labels and rows, hxtab_build.h's struct hx_block)
 *   the tab slot[row]: the choice's index, one aligned 32-bit store
 * A slot is a value, not a message: the worker compares it with the value it published last (shadow), so an edit is
 * never lost and never seen twice; it puts the value really applied back with a compare-exchange, so an edit made
 * meanwhile wins. Rows and choices are in hxtab_build.h HX_MENU's order. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HXS_MAGIC0 0x3562563158464c48ull /* "HLFX1Vb5" */
#define HXS_MAGIC1 0x584f424c49414d53ull /* "SMAILBOX" */
enum { HXS_VERSION = 4, HXS_BLOCK_BYTES = 6400, HXS_MAX_ROWS = 16 };
#define HXS_OTHER 0xffffffffu /* a slot: the current value is none of the row's choices */

enum hxs_row
{
    HXS_UPSCALER,
    HXS_RENDER,
    HXS_OUTPUT,
    HXS_FINISH_K,
    HXS_FINISH_E,
    HXS_DARKSPOT,
    HXS_FRAMEGEN,
    HXS_GENERATOR,
    HXS_MODE,
    HXS_SHARPNESS,
    HXS_COLOR,
    HXS_GAMETAA,
    HXS_KEEP,
    HXS_ROWS
};
static const uint8_t HXS_COUNT[HXS_ROWS] = {8, 3, 2, 7, 7, 4, 2, 5, 6, 4, 4, 2, 2};

enum hxs_grant { HXS_G_NONE, HXS_G_READY, HXS_G_REFUSED, HXS_G_REVOKED };
enum hxs_result { HXS_R_NONE, HXS_R_PENDING, HXS_R_APPLIED, HXS_R_ADJUSTED, HXS_R_REFUSED };

struct hxs_status /* seqlocked by hxs_mailbox.status_seq */
{
    uint32_t request_id, applied_id, result, refused_rows; /* refused_rows: a bit a row, of the last request */
    uint32_t requested[HXS_MAX_ROWS], applied[HXS_MAX_ROWS];
};
struct hxs_mailbox
{
    uint64_t magic0, magic1;
    uint32_t version, length, rows, block_off, block_len;
    uint32_t decision; /* 1 + the overlay's mode (menu_zero_strip.h) once the module chose it; 0: not yet */
    uint64_t self;     /* its own address: a stale or copied record has another */
    uint32_t grant, reason;
    uint32_t reserved[2];
    uint32_t slot[HXS_MAX_ROWS];  /* the offsets from here on are the rows' ABI */
    uint32_t avail[HXS_MAX_ROWS]; /* a bit a choice that can be picked now; 0: the row is off */
    uint32_t status_seq, status_pad;
    struct hxs_status status;
    uint32_t tail[10];
#ifdef __cplusplus
    alignas(64)
#else
    _Alignas(64)
#endif
        uint8_t block[HXS_BLOCK_BYTES];
};
#ifdef __cplusplus
#define HXS_ASSERT static_assert
#else
#define HXS_ASSERT _Static_assert
#endif
HXS_ASSERT(offsetof(struct hxs_status, request_id) == 0, "status request_id ABI");
HXS_ASSERT(offsetof(struct hxs_status, applied_id) == 4, "status applied_id ABI");
HXS_ASSERT(offsetof(struct hxs_status, result) == 8, "status result ABI");
HXS_ASSERT(offsetof(struct hxs_status, refused_rows) == 12, "status refused_rows ABI");
HXS_ASSERT(offsetof(struct hxs_status, requested) == 16, "status requested ABI");
HXS_ASSERT(offsetof(struct hxs_status, applied) == 80, "status applied ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, magic0) == 0, "magic0 ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, magic1) == 8, "magic1 ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, version) == 16, "version ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, length) == 20, "length ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, rows) == 24, "rows ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, block_off) == 28, "block_off ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, block_len) == 32, "block_len ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, decision) == 36, "decision ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, self) == 40, "self ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, grant) == 48, "grant ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, reason) == 52, "reason ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, reserved) == 56, "reserved ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, slot) == 64, "slot ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, avail) == 128, "avail ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, status_seq) == 192, "status_seq ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, status_pad) == 196, "status_pad ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, status) == 200, "status ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, tail) == 344, "tail ABI");
HXS_ASSERT(offsetof(struct hxs_mailbox, block) == 384, "block ABI");
HXS_ASSERT(sizeof(struct hxs_mailbox) == 6784 && (int)HXS_ROWS <= HXS_MAX_ROWS, "mailbox size");
#define HXS_INIT                                                                                                       \
    {HXS_MAGIC0, HXS_MAGIC1, HXS_VERSION, sizeof(struct hxs_mailbox), HXS_ROWS, offsetof(struct hxs_mailbox, block),   \
     HXS_BLOCK_BYTES, 0, 0, 0, 0, {0}, {0}, {0}, 0, 0, {0, 0, 0, 0, {0}, {0}}, {0}, {0}}

/* the constants, checked by the loader before anything else; at: where the record was read from */
static inline int hxs_header_ok(const struct hxs_mailbox *m, uint64_t at)
{
    return m->magic0 == HXS_MAGIC0 && m->magic1 == HXS_MAGIC1 && m->version == HXS_VERSION &&
           m->length == sizeof(struct hxs_mailbox) && m->rows == HXS_ROWS &&
           m->block_off == offsetof(struct hxs_mailbox, block) && m->block_len == HXS_BLOCK_BYTES && at && m->self == at;
}
static inline void hxs_open(struct hxs_mailbox *m)
{
    for (int i = 0; i < HXS_MAX_ROWS; i++)
        __atomic_store_n(&m->slot[i], HXS_OTHER, __ATOMIC_RELAXED);
    __atomic_store_n(&m->self, (uint64_t)(uintptr_t)m, __ATOMIC_RELEASE);
}
static inline uint32_t hxs_grant(const struct hxs_mailbox *m) { return __atomic_load_n(&m->grant, __ATOMIC_ACQUIRE); }
static inline int hxs_valid(const struct hxs_mailbox *m, int row, uint32_t v)
{
    return row >= 0 && row < HXS_ROWS && v < HXS_COUNT[row] &&
           ((__atomic_load_n(&m->avail[row], __ATOMIC_ACQUIRE) >> v) & 1u);
}

/* a table's native index -> the menu's value (-1: this build has none), and back (HXS_OTHER: not among them) */
static inline int hxs_to_menu(const int8_t *table, uint32_t n, uint32_t native)
{
    return native < n ? table[native] : -1;
}
static inline uint32_t hxs_to_native(const int8_t *table, uint32_t n, int value)
{
    for (uint32_t i = 0; value >= 0 && i < n; i++)
        if (table[i] == value)
            return i;
    return HXS_OTHER;
}

/* ---- the module's worker (one thread) ---- */
struct hxs_worker
{
    uint32_t shadow[HXS_MAX_ROWS], seen[HXS_MAX_ROWS];
    uint64_t seen_t;
    int dirty;
};
struct hxs_request
{
    uint32_t id, rows, value[HXS_MAX_ROWS]; /* rows: a bit a changed row */
};
static inline void hxs_worker_init(struct hxs_worker *w)
{
    memset(w, 0, sizeof(*w));
    for (int i = 0; i < HXS_MAX_ROWS; i++)
        w->shadow[i] = w->seen[i] = HXS_OTHER;
}
static inline void hxs_status_write(struct hxs_mailbox *m, const struct hxs_status *s)
{
    const uint32_t q = __atomic_load_n(&m->status_seq, __ATOMIC_RELAXED);
    __atomic_store_n(&m->status_seq, q + 1u, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&m->status.request_id, s->request_id, __ATOMIC_RELAXED);
    __atomic_store_n(&m->status.applied_id, s->applied_id, __ATOMIC_RELAXED);
    __atomic_store_n(&m->status.result, s->result, __ATOMIC_RELAXED);
    __atomic_store_n(&m->status.refused_rows, s->refused_rows, __ATOMIC_RELAXED);
    for (int i = 0; i < HXS_MAX_ROWS; ++i)
    {
        __atomic_store_n(&m->status.requested[i], s->requested[i], __ATOMIC_RELAXED);
        __atomic_store_n(&m->status.applied[i], s->applied[i], __ATOMIC_RELAXED);
    }
    __atomic_store_n(&m->status_seq, q + 2u, __ATOMIC_RELEASE);
}
/* 1: a whole snapshot; 0: a write was under way */
static inline int hxs_status_read(const struct hxs_mailbox *m, struct hxs_status *out)
{
    const uint32_t q = __atomic_load_n(&m->status_seq, __ATOMIC_ACQUIRE);
    if (q & 1u)
        return 0;
    out->request_id = __atomic_load_n(&m->status.request_id, __ATOMIC_RELAXED);
    out->applied_id = __atomic_load_n(&m->status.applied_id, __ATOMIC_RELAXED);
    out->result = __atomic_load_n(&m->status.result, __ATOMIC_RELAXED);
    out->refused_rows = __atomic_load_n(&m->status.refused_rows, __ATOMIC_RELAXED);
    for (int i = 0; i < HXS_MAX_ROWS; ++i)
    {
        out->requested[i] = __atomic_load_n(&m->status.requested[i], __ATOMIC_RELAXED);
        out->applied[i] = __atomic_load_n(&m->status.applied[i], __ATOMIC_RELAXED);
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    return __atomic_load_n(&m->status_seq, __ATOMIC_RELAXED) == q;
}
/* the values that apply now, into the slots nobody edited since */
static inline void hxs_publish(struct hxs_mailbox *m, struct hxs_worker *w, const uint32_t *value, const uint32_t *avail)
{
    for (int i = 0; i < HXS_ROWS; i++)
    {
        __atomic_store_n(&m->avail[i], avail[i], __ATOMIC_RELEASE);
        uint32_t was = w->shadow[i];
        if (__atomic_compare_exchange_n(&m->slot[i], &was, value[i], 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            w->shadow[i] = value[i];
    }
}
/* the edits, once the slots stood still for settle ticks (a row stepped through quickly is one request). An edit that
 * is no choice, or one not available now, is put back. 1: *r is a new request */
static inline int hxs_collect(struct hxs_mailbox *m, struct hxs_worker *w, uint64_t now, uint64_t settle,
                              struct hxs_request *r)
{
    int edits = 0, moved = 0;
    for (int i = 0; i < HXS_ROWS; i++)
    {
        const uint32_t v = __atomic_load_n(&m->slot[i], __ATOMIC_ACQUIRE);
        edits |= v != w->shadow[i];
        moved |= v != w->seen[i];
        w->seen[i] = v;
    }
    if (!edits)
    {
        w->dirty = 0;
        return 0;
    }
    if (!w->dirty || moved)
    {
        w->dirty = 1, w->seen_t = now;
        if (settle)
            return 0;
    }
    if (now - w->seen_t < settle)
        return 0;
    w->dirty = 0;
    struct hxs_status s;
    (void)hxs_status_read(m, &s); /* this thread is its only writer */
    memset(r, 0, sizeof(*r));
    s.refused_rows = 0;
    for (int i = 0; i < HXS_ROWS; i++)
    {
        const uint32_t v = w->seen[i];
        if (v == w->shadow[i])
            continue;
        s.requested[i] = v;
        if (hxs_valid(m, i, v))
        {
            r->rows |= 1u << i, r->value[i] = v;
            w->shadow[i] = v;
            continue;
        }
        s.refused_rows |= 1u << i;
        uint32_t bad = v;
        (void)__atomic_compare_exchange_n(&m->slot[i], &bad, w->shadow[i], 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    }
    r->id = ++s.request_id;
    if (!r->rows)
        s.applied_id = s.request_id;
    s.result = r->rows ? HXS_R_PENDING : HXS_R_REFUSED;
    hxs_status_write(m, &s);
    return r->rows != 0;
}
/* the request is through the menu's own rules and written: value[] is what applies now (its rules can change another
 * row, or this one) */
static inline void hxs_finish(struct hxs_mailbox *m, struct hxs_worker *w, const struct hxs_request *r,
                              const uint32_t *value, const uint32_t *avail)
{
    struct hxs_status s;
    (void)hxs_status_read(m, &s);
    s.applied_id = r->id;
    s.result = s.refused_rows ? HXS_R_ADJUSTED : HXS_R_APPLIED;
    for (int i = 0; i < HXS_ROWS; i++)
    {
        s.applied[i] = value[i];
        if (((r->rows >> i) & 1u) && value[i] != r->value[i])
            s.result = HXS_R_ADJUSTED;
    }
    hxs_publish(m, w, value, avail);
    hxs_status_write(m, &s);
}
