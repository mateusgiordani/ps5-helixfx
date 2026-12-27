/* SPDX-License-Identifier: GPL-3.0-only
 * Pure builders. Addresses are relocated user VAs unless marked RVA.
 * The installer owns mapping, lifetime, preimage and publication checks.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "gfxtab_build.h"
#pragma GCC diagnostic pop

struct hx_text { uint64_t vt, chars; };
struct hx_entry { uint32_t hash, reserved; struct hx_text object; };
struct hx_row { uint32_t title, count, values[6], reserved[8]; };
struct hx_block {
    _Alignas(64) uint32_t ready;
    uint32_t count, used, title, abi, length, reserved[10];
    uint8_t request[64], response[64];
    struct hx_row rows[9];
    struct hx_entry entries[64];
    char strings[1792];
};

/* Upper bounds before interning. Each row starts with its title. */
#define HX_MENU(X) \
    X("Upscaler", "Game TAA", "FSR4 Lite", "FSR4 Full", "Model E", "Model K", "Model K Hybrid") \
    X("Render Resolution", "720P", "1080P", "1440P") \
    X("Output", "1440P", "4K") \
    X("Frame Gen", "OFF", "ON") \
    X("FG Mode", "LOCK 60 FG", "30->60", "60->120", "40->120") \
    X("Generator", "MOTION", "MOTION-X", "FSR3", "Lossless") \
    X("UI-Mask", "ON", "OFF", "DEBUG") \
    X("Game TAA", "SKIP", "RUN")
#define HX_ROW_COUNT(...) +1
#define HX_LABELS(...) +sizeof((const char *[]){__VA_ARGS__}) / sizeof(char *)
#define HX_BYTES(...) +sizeof((char [][32]){__VA_ARGS__})
enum { HX_ROWS = 0 HX_MENU(HX_ROW_COUNT), HX_LABEL_COUNT = 1 HX_MENU(HX_LABELS),
       HX_STRING_BYTES = sizeof("HelixFX") HX_MENU(HX_BYTES) };
#undef HX_ROW_COUNT
#undef HX_LABELS
#undef HX_BYTES

_Static_assert(sizeof(uintptr_t) == 8, "64-bit target");
_Static_assert(GT_SITE == 0x51d2055u && GT_SITE_LEN == 8u, "GT build");
_Static_assert(GT_SITE + GT_SITE_LEN <= 0x51d207eu, "foreign GT");
_Static_assert(GT_BLOCK_LEN == 0x91u, "tab template");
_Static_assert(GX_SITE == 0x1f6b340u && GX_SITE_LEN == 8u, "GX build");
_Static_assert(sizeof(struct hx_text) == 16, "text object");
_Static_assert(offsetof(struct hx_text, chars) == 8, "text pointer");
_Static_assert(sizeof(struct hx_entry) == 24, "lookup stride");
_Static_assert(offsetof(struct hx_entry, object) == 8, "object offset");
_Static_assert(sizeof(struct hx_row) == 64, "logical row");
_Static_assert(offsetof(struct hx_block, rows) == 192, "row offset");
_Static_assert(offsetof(struct hx_block, entries) == 768, "lookup offset");
_Static_assert(offsetof(struct hx_block, strings) == 2304, "string offset");
_Static_assert(sizeof(struct hx_block) == 4096, "module budget");
_Static_assert(HX_ROWS == 8 || HX_ROWS == 9, "scope");
_Static_assert(HX_LABEL_COUNT <= 64 && HX_STRING_BYTES <= 1792, "text budget");
_Static_assert(4u*131072u + 8u*163840u + 64u <= 2097152u, "tiny fits");
_Static_assert(offsetof(struct hx_block, ready) == 0 && offsetof(struct hx_block, count) == 4, "GX fields");

#define HX_LIMIT (UINT64_C(1) << 47)
#define HX_BSS_LO 0xe7c5500u
#define HX_BSS_HI 0xe7c8000u
#define HX_FOREIGN 0x51d207eu
struct hx_range { uint64_t va, size; };

static inline int hx_valid(uint64_t va, uint64_t n) {
    return va && va < HX_LIMIT && n && n <= HX_LIMIT - va;
}

static inline int hx_overlap(struct hx_range a, struct hx_range b) {
    return a.va < b.va + b.size && b.va < a.va + a.size;
}

/* Include pending reservations and prior handlers in taken. Pass actual map extents. */
static inline int hxtab_ranges_safe(uint64_t base, const struct hx_range *writes, size_t n,
                                    const struct hx_range *maps, size_t nm,
                                    const struct hx_range *taken, size_t nt) {
    if (base > HX_LIMIT - HX_BSS_HI || !writes || !n || !maps || !nm || (nt && !taken))
        return 0;
    for (size_t j = 0; j < nt; ++j)
        if (!hx_valid(taken[j].va, taken[j].size)) return 0;
    for (size_t i = 0; i < n; ++i) {
        struct hx_range r = writes[i];
        if (!hx_valid(r.va, r.size) ||
            hx_overlap(r, (struct hx_range){base + HX_BSS_LO, HX_BSS_HI - HX_BSS_LO}) ||
            hx_overlap(r, (struct hx_range){base + HX_FOREIGN, 1})) return 0;
        int mapped = 0;
        for (size_t j = 0; j < nm; ++j) {
            if (!hx_valid(maps[j].va, maps[j].size)) return 0;
            if (r.va >= maps[j].va && r.va + r.size <= maps[j].va + maps[j].size) mapped = 1;
        }
        if (!mapped) return 0;
        for (size_t j = 0; j < nt; ++j)
            if (hx_overlap(r, taken[j])) return 0;
        for (size_t j = 0; j < i; ++j)
            if (hx_overlap(r, writes[j])) return 0;
    }
    return 1;
}

static inline int hxtab_rel32(uint64_t next, uint64_t dst, void *out) {
    if (!hx_valid(next, 1) || !hx_valid(dst, 1)) return 0;
    int64_t delta = (int64_t)dst - (int64_t)next;
    if (delta < INT32_MIN || delta > INT32_MAX) return 0;
    int32_t d = (int32_t)delta;
    memcpy(out, &d, 4);
    return 1;
}

static inline uint32_t hx_hash(const char *s) {
    uint32_t h = 2166136261u;
    for (const char *p = "HelixFX/v15/"; *p; ++p) h = (h ^ (uint8_t)*p) * 16777619u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

struct hx_catalog {
    uint64_t va, vt;
    const uint32_t *reserved;
    size_t n;
};

/* Only used on a private, zero-initialized construction buffer. */
static inline uint32_t hx_intern(struct hx_block *b, struct hx_catalog c, const char *s) {
    uint32_t h = hx_hash(s);
    uint64_t start = c.va + offsetof(struct hx_block, strings);
    if (!h) return 0;
    for (size_t i = 0; i < c.n; ++i)
        if (c.reserved[i] == h) return 0;
    for (size_t i = 0; i < GX_NTEXT; ++i)
        if (GX_TEXT[i].hash == h) return 0;
    for (uint32_t i = 0; i < b->count; ++i) {
        const struct hx_entry *e = b->entries + i;
        if (e->hash == h)
            return strcmp(b->strings + (e->object.chars - start), s) == 0 ? h : 0;
    }
    size_t len = strlen(s) + 1;
    if (b->count >= 64 || len > sizeof b->strings - b->used) return 0;
    b->entries[b->count++] = (struct hx_entry){h, 0, {c.vt, start + b->used}};
    memcpy(b->strings + b->used, s, len);
    b->used += (uint32_t)len;
    return h;
}

/* Leave ready clear until separately published. Discard staging on failure. */
static inline int hxtab_block_init(struct hx_block *b, struct hx_catalog c) {
#define HX_NAMES(...) {__VA_ARGS__},
    static const char *const names[HX_ROWS][7] = { HX_MENU(HX_NAMES) };
#undef HX_NAMES
#undef HX_MENU
    memset(b, 0, sizeof *b);
    if (!hx_valid(c.va, sizeof *b) || c.va % 64 || !hx_valid(c.vt, 24) || (c.n && !c.reserved)) return 0;
    b->abi = 1;
    b->length = sizeof *b;
    b->title = hx_intern(b, c, "HelixFX");
    if (!b->title) return 0;
    for (unsigned i = 0; i < HX_ROWS; ++i) {
        struct hx_row *r = b->rows + i;
        r->title = hx_intern(b, c, names[i][0]);
        if (!r->title) return 0;
        for (unsigned j = 1; j < 7 && names[i][j]; ++j) {
            uint32_t h = hx_intern(b, c, names[i][j]);
            if (!h) return 0;
            r->values[r->count++] = h;
        }
    }
    return 1;
}

enum hx_gx_kind { HX_GX_UNSAFE, HX_GX_ORIG, HX_GX_CHAIN };
struct hx_route { enum hx_gx_kind kind; uint64_t prior; };
/* Supply only verified, compatible executable entries from a stopped snapshot.
 * A terminal entry requires independent assurance it cannot re-enter GX. */
struct hx_exec { uint64_t va; uint8_t first[5]; };
#define HX_GX_MAX 112u
#define HX_GT_MAX (GT_TAB_LEN + 40u)

static inline struct hx_route hxtab_gx_classify(uint64_t site, const uint8_t pre[8], uint64_t stub,
                                               const struct hx_exec *known, size_t n) {
    const struct hx_route bad = {HX_GX_UNSAFE, 0};
    struct hx_range s = {site, 8}, x = {stub, HX_GX_MAX};
    if (!hx_valid(site, 9) || !hx_valid(stub, x.size) || hx_overlap(s, x)) return bad;
    if (!memcmp(pre, GX_SITE_ORIG, 8)) return (struct hx_route){HX_GX_ORIG, site + 8};
    if (*pre != 0xe9 || !known) return bad;
    uint64_t pc = site, seen[8];
    for (size_t i = 0; i < 8; ++i) {
        int32_t d;
        memcpy(&d, pre + 1, 4);
        pc = (uint64_t)((int64_t)pc + 5 + d);
        struct hx_range p = {pc, 5};
        if (!hx_valid(pc, 5) || hx_overlap(p, s) || hx_overlap(p, x)) return bad;
        for (size_t j = 0; j < i; ++j)
            if (seen[j] == pc) return bad;
        seen[i] = pc;
        size_t k = 0;
        while (k < n && known[k].va != pc) ++k;
        if (k == n) return bad;
        pre = known[k].first;
        if (*pre != 0xe9) return (struct hx_route){HX_GX_CHAIN, seen[0]};
    }
    return bad;
}

static inline int hxtab_gx_hook(uint8_t h[5], uint64_t site, uint64_t stub) {
    if (!hx_valid(site, 8) || !hxtab_rel32(site + 5, stub, h + 1)) return 0;
    h[0] = 0xe9;
    return 1;
}

static inline int hxtab_gt_hook(uint8_t h[8], uint64_t base, uint64_t stub) {
    if (base > HX_LIMIT - GT_SITE - 8 || !hxtab_rel32(base + GT_SITE + 5, stub, h + 1)) return 0;
    h[0] = 0xe8;
    h[5] = 0x0f; h[6] = 0x1f; h[7] = 0;
    return 1;
}

struct hx_source { uint64_t va; int cell; };
static inline int hx_source_ok(struct hx_source src, uint64_t code, size_t len) {
    struct hx_range data = {src.va, src.cell ? 8 : sizeof(struct hx_block)};
    return hx_valid(code, len) && hx_valid(src.va, data.size) && !(src.va % (src.cell ? 8 : 64)) &&
           !hx_overlap(data, (struct hx_range){code, len});
}

/* Fixed upper bounds below, with local short branches fixed up by label. */
#define HX_EMIT(...) do { const uint8_t part[] = {__VA_ARGS__}; \
    memcpy(b + pos, part, sizeof part); pos += sizeof part; } while (0)
#define HX_ADDR(v) do { memcpy(b + pos, &(v), 8); pos += 8; } while (0)

static inline size_t hxtab_gx_build(uint8_t b[HX_GX_MAX], uint64_t at, struct hx_source src,
                                     struct hx_route route) {
    if (!hx_source_ok(src, at, HX_GX_MAX) ||
        (route.kind != HX_GX_ORIG && route.kind != HX_GX_CHAIN) ||
        (route.prior >= at && route.prior < at + HX_GX_MAX)) return 0;
    size_t pos = 0, miss[4], n = 0;
    HX_EMIT(0x9c, 0x50, 0x41,0x52, 0x41,0x53); /* flags, rax, r10, r11 */
    HX_EMIT(0x49,0xba);
    HX_ADDR(src.va);
    if (src.cell) {
        HX_EMIT(0x4d,0x8b,0x12, 0x4d,0x85,0xd2, 0x74,0); /* r10 = *cell */
        miss[n++] = pos - 1;
    }
    HX_EMIT(0x41,0x83,0x3a,1, 0x75,0); /* ready */
    miss[n++] = pos - 1;
    HX_EMIT(0x45,0x8b,0x5a,4, 0x41,0x83,0xfb,64, 0x77,0); /* count */
    miss[n++] = pos - 1;
    HX_EMIT(0x49,0x81,0xc2,0,3,0,0); /* advance to entries */
    size_t scan = pos;
    HX_EMIT(0x45,0x85,0xdb, 0x74,0);
    miss[n++] = pos - 1;
    HX_EMIT(0x41,0x3b,0x32, 0x74,0); /* esi == entry.hash */
    size_t hit = pos - 1;
    HX_EMIT(0x49,0x83,0xc2,24, 0x41,0xff,0xcb, 0xeb,0);
    b[pos - 1] = (uint8_t)(scan - pos);
    b[hit] = (uint8_t)(pos - hit - 1);
    HX_EMIT(0x49,0x8d,0x42,8, 0x48,0x89,0x44,0x24,16); /* replace saved rax */
    HX_EMIT(0x41,0x5b, 0x41,0x5a, 0x58,0x9d,0xc3);
    for (size_t i = 0; i < n; ++i) b[miss[i]] = (uint8_t)(pos - miss[i] - 1);
    HX_EMIT(0x41,0x5b, 0x41,0x5a, 0x58,0x9d);
    if (route.kind == HX_GX_ORIG) {
        memcpy(b + pos, GX_SITE_ORIG, GX_SITE_LEN);
        pos += GX_SITE_LEN;
    }
    HX_EMIT(0xe9);
    return hxtab_rel32(at + pos + 4, route.prior, b + pos) ? pos + 4 : 0;
}

struct hx_descriptor { uint32_t page, id, title, pane; };
_Static_assert(sizeof(struct hx_descriptor) == 16, "GT descriptor");

static inline size_t hxtab_gt_build(uint8_t b[HX_GT_MAX], uint64_t base, uint64_t at,
                                    struct hx_source src, struct hx_descriptor desc) {
    if (!hx_source_ok(src, at, HX_GT_MAX) || base > HX_LIMIT - HX_BSS_HI ||
        !desc.page || !desc.id || !desc.title || !desc.pane || desc.page == 0x7a62ca2du ||
        desc.id == 0xbc098ed9u || desc.title == GX_TAB_TITLE) return 0;
    size_t pos = 0, null_branch = 0;
    HX_EMIT(0x50, 0x48,0xb8); /* preserve rax across readiness guard */
    HX_ADDR(src.va);
    if (src.cell) {
        HX_EMIT(0x48,0x8b,0x00, 0x48,0x85,0xc0, 0x0f,0x84,0,0,0,0);
        null_branch = pos - 4;
    }
    HX_EMIT(0x83,0x38,1, 0x0f,0x85,0,0,0,0);
    size_t inactive = pos - 4;
    HX_EMIT(0x58, 0x53, 0x41,0x54, 0x41,0x57);
    size_t body = pos;
    for (unsigned i = 0; i < GT_BLOCK_LEN;) {
        if (i == GT_LOAD) {
            i = GT_LOAD_END;
        } else if (i == GT_STORE) {
            for (unsigned k = 0; k < 16; k += 8) {
                HX_EMIT(0x48,0xb8);
                memcpy(b + pos, (const uint8_t *)&desc + k, 8);
                pos += 8;
                HX_EMIT(0x49,0x89,0x44,0x24,0x28 + k);
            }
            i = GT_STORE_END;
        } else {
            b[pos++] = GT_BLOCK_ORIG[i++];
        }
    }
    b[body + GT_JE + 1] = (uint8_t)(pos - body - GT_JE - 2);
    for (size_t i = 0; i < sizeof GT_REL / sizeof *GT_REL; ++i) {
        size_t field = body + gt_at(GT_REL[i].off);
        if (!hxtab_rel32(at + field + 4, base + GT_REL[i].target, b + field)) return 0;
    }
    HX_EMIT(0x41,0x5f, 0x41,0x5c, 0x5b, 0xeb,1); /* skip dormant pop */
    if (!hxtab_rel32(at + inactive + 4, at + pos, b + inactive) ||
        (null_branch && !hxtab_rel32(at + null_branch + 4, at + pos, b + null_branch))) return 0;
    HX_EMIT(0x58);
    memcpy(b + pos, GT_SITE_ORIG, GT_SITE_LEN);
    pos += GT_SITE_LEN;
    HX_EMIT(0xc3);
    return pos;
}
#undef HX_ADDR
#undef HX_EMIT
