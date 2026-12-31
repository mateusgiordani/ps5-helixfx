/* SPDX-License-Identifier: GPL-3.0-only */
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <sys/mman.h>
#include "../hxtab_build.h"

static uint64_t target(const uint8_t *field, uint64_t next) {
    int32_t d;
    memcpy(&d, field, 4);
    return (uint64_t)((int64_t)next + d);
}

static void ranges(void) {
    const uint64_t base = UINT64_C(0x300000000);
    struct hx_range map = {base, HX_BSS_HI + 4096};
    struct hx_range w[] = {{base + GT_SITE, 8}, {base + GX_SITE, 5}, {base + HX_BSS_LO - 1, 1}};
#define SAFE() hxtab_ranges_safe(base, w, 3, &map, 1, NULL, 0)
    assert(SAFE());
    assert(!hxtab_ranges_safe(base, w, 3, &map, 1, w + 2, 1));
    w[2].size++;
    assert(!SAFE());
    w[2].size = HX_BSS_HI - HX_BSS_LO + 2;
    assert(!SAFE());
    w[2] = (struct hx_range){base + HX_BSS_HI - 1, 2};
    assert(!SAFE());
    w[2].va++;
    assert(SAFE());
    w[2] = (struct hx_range){base + HX_FOREIGN - 1, 1};
    assert(SAFE());
    w[2].va++;
    assert(!SAFE());
    w[2].va += 6;
    assert(!SAFE());
    w[2].va++;
    assert(SAFE());
    const struct hx_range slots[] = {{0xe7c54e8, 0x2b18}, {0xe7c7010, 4}, {0xe7c7180, 128},
                                     {0xe7c7210, 4}, {0xe7c7218, 8}};
    for (unsigned i = 0; i < sizeof slots / sizeof *slots; ++i) {
        w[2] = (struct hx_range){base + slots[i].va, slots[i].size};
        assert(!SAFE());
        w[2].size = 1;
        assert(!SAFE());
        w[2].va += slots[i].size - 1;
        assert(!SAFE());
    }
    w[2] = w[0];
    assert(!SAFE());
    w[2] = (struct hx_range){UINT64_MAX, 2};
    assert(!SAFE());
    w[2] = (struct hx_range){base - 1, 2};
    assert(!SAFE());
    w[2] = (struct hx_range){base, 0};
    assert(!SAFE());
#undef SAFE
    int32_t d;
    assert(hxtab_rel32(base, base + INT32_MIN, &d) && d == INT32_MIN);
    assert(hxtab_rel32(base, base + INT32_MAX, &d) && d == INT32_MAX);
    assert(!hxtab_rel32(base, base + INT32_MIN - 1, &d));
    assert(!hxtab_rel32(base, base + INT32_MAX + 1, &d));
    assert(d == INT32_MAX);
}

static void classification(void) {
    const uint64_t s = GX_SITE + 0x400000, x = s + 0x1000;
    uint8_t pre[8] = {0,0,0,0,0,0xab,0xcd,0xef};
    struct hx_exec known[] = {{0x7000, {0xc3}}, {0xa000, {0xc3}}};
#define ROUTE() hxtab_gx_classify(s, pre, x, known, 2)
    assert(ROUTE().kind == HX_GX_UNSAFE);
    memcpy(pre, GX_SITE_ORIG, 8);
    assert(ROUTE().kind == HX_GX_ORIG && ROUTE().prior == s + 8);
    pre[7] ^= 1;
    assert(ROUTE().kind == HX_GX_UNSAFE);
    uint64_t bad[] = {s, s + 1, s + 7, x, x + 1, 0x1234};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i) {
        assert(hxtab_gx_hook(pre, s, bad[i]));
        assert(ROUTE().kind == HX_GX_UNSAFE);
    }
    memcpy(pre + 5, GX_SITE_ORIG + 5, 3);
    assert(hxtab_gx_hook(pre, s, known[0].va));
    assert(!memcmp(pre + 5, GX_SITE_ORIG + 5, 3));
    assert(ROUTE().kind == HX_GX_CHAIN && ROUTE().prior == known[0].va);
    pre[6] ^= 1;
    assert(ROUTE().kind == HX_GX_UNSAFE);
    pre[6] ^= 1;
    assert(hxtab_gx_hook(known[0].first, known[0].va, known[1].va));
    assert(ROUTE().prior == known[0].va);
    assert(hxtab_gx_hook(known[1].first, known[1].va, known[0].va));
    assert(ROUTE().kind == HX_GX_UNSAFE);
    assert(hxtab_gx_hook(known[0].first, known[0].va, s));
    assert(ROUTE().kind == HX_GX_UNSAFE);
    int32_t null_jump = -(int32_t)(s + 5);
    memcpy(pre + 1, &null_jump, 4);
    assert(ROUTE().kind == HX_GX_UNSAFE);
    assert(!hxtab_gx_hook(pre, s, UINT64_C(1) << 34));
    struct hx_exec hops[9] = {0};
    for (unsigned i = 0; i < 9; ++i) hops[i].va = x + 256 + 16*i;
    assert(hxtab_gx_hook(pre, s, hops[0].va));
    for (unsigned i = 0; i < 7; ++i)
        assert(hxtab_gx_hook(hops[i].first, hops[i].va, hops[i+1].va));
    assert(hxtab_gx_classify(s, pre, x, hops, 9).kind == HX_GX_CHAIN);
    assert(hxtab_gx_hook(hops[7].first, hops[7].va, hops[8].va));
    assert(hxtab_gx_classify(s, pre, x, hops, 9).kind == HX_GX_UNSAFE);
    assert(hxtab_gx_hook(hops[1].first, hops[1].va, s - GX_SITE + 0x8f6ae70));
    assert(hxtab_gx_classify(s, pre, x, hops, 9).kind == HX_GX_DORMANT);
#undef ROUTE
}

static void staging(void) {
    const uint64_t base = UINT64_C(0x300000000), gt = base + GT_PREF, gx = gt + HX_GT_MAX;
    struct hx_range map = {base - UINT64_C(0x80000000), UINT64_C(0x110000000)};
    struct hx_range occupied = {gx + HX_GX_MAX - 1, 1};
    struct hx_sites stock;
    memcpy(stock.gx, GX_SITE_ORIG, 8);
    memcpy(stock.gt, GT_SITE_ORIG, 8);
    struct hx_plan plan = {0}, empty = {0};
    for (unsigned i = 0; i < 16; ++i) {
        struct hx_sites corrupt = stock;
        (i < 8 ? corrupt.gx : corrupt.gt)[i % 8] ^= 1;
        struct hx_sites saved = corrupt;
        assert(hxtab_plan(&plan, &corrupt, base, gx, gt, &map, 1, NULL, 0) == HX_REFUSED);
        assert(!memcmp(&corrupt, &saved, sizeof saved) && !memcmp(&plan, &empty, sizeof plan));
    }
    const uint64_t foreign[] = {0x8f6b880, 0xe802300, 0x8f6ae70};
    for (unsigned i = 0; i < 3; ++i) {
        struct hx_sites radio = stock;
        assert(hxtab_gx_hook(radio.gx, base + GX_SITE, base + foreign[i]));
        memset(radio.gx + 5, 0x90, 3);
        struct hx_sites saved = radio;
        assert(hxtab_plan(&plan, &radio, base, gx, gt, &map, 1, NULL, 0) == HX_DORMANT);
        assert(!memcmp(&saved, &radio, sizeof saved) && !memcmp(&plan, &empty, sizeof plan));
        struct hx_exec known = {base + foreign[i], {0xc3}};
        assert(hxtab_gx_classify(base + GX_SITE, radio.gx, gx, &known, 1).kind == HX_GX_DORMANT);
    }
    assert(hxtab_plan(&plan, &stock, base, gx, gt, &map, 1, &occupied, 1) == HX_REFUSED);
    assert(hxtab_plan(&plan, &stock, base, gx, gt, NULL, 0, NULL, 0) == HX_REFUSED);
    assert(hxtab_plan(&plan, &stock, base, gt, gt, &map, 1, NULL, 0) == HX_REFUSED);
    assert(hxtab_plan(&plan, &stock, base, base + GX_SITE + 5 + INT32_MAX + 1, gt, &map, 1, NULL, 0) == HX_REFUSED);
    assert(hxtab_plan(&plan, &stock, base, gx, base + GT_SITE + 5 + INT32_MIN - 1, &map, 1, NULL, 0) == HX_REFUSED);
    assert(!memcmp(&plan, &empty, sizeof plan));
    assert(hxtab_plan(&plan, &stock, base, gx, gt, &map, 1, NULL, 0) == HX_STAGED);
    assert(!memcmp(plan.after.gx + 5, stock.gx + 5, 3));
    for (size_t n = 0; n <= 13; ++n) {
        struct hx_sites image = stock;
        for (size_t i = 0; i < n; ++i) {
            if (i < 5) image.gx[i] = plan.after.gx[i];
            else image.gt[i-5] = plan.after.gt[i-5];
        }
        struct hx_sites changed = image;
        changed.gx[0] ^= 1;
        struct hx_sites saved = changed;
        assert(!hxtab_rollback(&changed, &plan, n) && !memcmp(&saved, &changed, sizeof saved));
        assert(hxtab_rollback(&image, &plan, n) && !memcmp(&image, &stock, sizeof stock));
    }
}

static void catalog(struct hx_block *b) {
    uint32_t collision = hx_hash("Keep after restart");
    struct hx_catalog c = {(uintptr_t)b, 0x400000 + GX_VT, &collision, 1};
    assert(!hxtab_block_init(b, c) && !b->ready);
    c.n = 0;
    assert(hxtab_block_init(b, c));
    assert(!b->ready && b->version == HXTAB_VER && b->length == sizeof *b && b->title == hx_hash("HelixFX"));
    static const char *const expected[][11] = {
        {"Upscaler", "ROCKSTAR NATIVE", "GAME TAA", "FSR4-SOLIZ", "FSR4", "HELIXSR E",
         "HELIXSR E FAST", "HELIXSR K", "HELIXSR K HYBRID"},
        {"Render resolution", "1440P", "1080P", "720P"}, {"Output", "1440P", "4K"},
        {"Hybrid finish", "LANCZOS2-AR", "LS1", "EASU", "CATMULL-ROM", "JINC2-AR", "BILINEAR", "CR-SHARP"},
        {"1440P to 4K", "CATMULL-ROM", "LANCZOS2-AR", "JINC2-AR", "EASU", "LS1", "BILINEAR", "CR-SHARP"},
        {"Dark-spot fix", "OFF", "LOW", "MED", "HIGH"}, {"Frame gen", "OFF", "ON"},
        {"Generator", "MOTION", "MOTION-X", "FSR3", "LSFG 3.1", "LSFG 4.0"},
        {"Mode", "40 LOCK 120HZ", "UNLOCK 120HZ", "30 LOCK", "UNLOCK 60HZ", "OFF (30)", "LOCK 60 FG"},
        {"Sharpness", "OFF", "LOW", "MED", "HIGH"}, {"Color & contrast", "OFF", "SUBTLE", "VIVID", "CINEMA"},
        {"Game TAA", "SKIP", "RUN"},
        {"Keep after restart", "OFF", "ON"}
    };
    assert(b->row_count == sizeof expected / sizeof *expected && HX_CHOICES == 10);
    for (unsigned i = 0; i < b->row_count; ++i) {
        const struct hx_row *row = b->rows + i;
        assert(row->count <= HX_CHOICES);
        for (unsigned j = 0; j <= HX_CHOICES; ++j) {
            const char *name = expected[i][j];
            assert(!!name == (j <= row->count));
            uint32_t key = j ? row->values[j-1] : row->title;
            if (!name) { assert(!key); continue; }
            assert(key == hx_hash(name));
            unsigned k = 0;
            while (k < b->count && b->entries[k].hash != key) ++k;
            assert(k < b->count && !strcmp(name, (const char *)(uintptr_t)b->entries[k].object.chars));
        }
    }
    printf("hxtab: %u rows, %u labels, %u string bytes\n", b->row_count, b->count, b->used);
    for (unsigned i = 0; i < b->count; ++i) {
        struct hx_entry *e = b->entries + i;
        assert(e->object.vt == c.vt);
        const char *p = (const char *)(uintptr_t)e->object.chars;
        assert(p >= b->strings && p < b->strings + b->used);
        assert(memchr(p, 0, (size_t)(b->strings + b->used - p)));
        assert(hx_hash(p) == e->hash);
        for (unsigned j = 0; j < i; ++j) assert(e->hash != b->entries[j].hash);
    }
    assert(hx_hash("6501de26") == hx_hash("0b1fe4ad"));
    assert(hx_intern(b, c, "6501de26"));
    struct hx_block prior = *b;
    assert(!hx_intern(b, c, "0b1fe4ad") && !memcmp(&prior, b, sizeof prior));
    assert(hxtab_block_init(b, c));
    char fill[sizeof b->strings + 1];
    memset(fill, 'x', sizeof fill);
    size_t left = sizeof b->strings - b->used;
    fill[left] = 0;
    struct hx_block saved = *b;
    assert(!hx_intern(b, c, fill) && !memcmp(b, &saved, sizeof saved));
    fill[left-1] = 0;
    assert(hx_intern(b, c, fill) && b->used == sizeof b->strings);
    assert(!hx_intern(b, c, "exhausted"));
    assert(hxtab_block_init(b, c) && !memcmp(b, &saved, sizeof saved));
    while (b->count < HX_LABEL_CAP) {
        char name[16];
        snprintf(name, sizeof name, "test%u", b->count);
        assert(hx_intern(b, c, name));
    }
    assert(!hx_intern(b, c, "overflow"));
}

/* Write only to the runner's private file for independent decoding. */
static FILE *instructions;
static void dump(const uint8_t *code, size_t n) {
    assert(fwrite(code, 1, n, instructions) == n);
}

extern int dormant(void *, const void *);
__asm__(".text\n.globl dormant\ndormant:\n"
        "push %r14\n mov %rsi,%r14\n call *%rdi\n sete %al\n"
        "movzbl %al,%eax\n pop %r14\n ret\n");

static void tab(struct hx_source src) {
    uint8_t b[HX_GT_MAX], h[8];
    uint64_t base = 0x100000000, at = base + GT_PREF;
    struct hx_descriptor desc = {hx_hash("page"), hx_hash("id"), hx_hash("HelixFX"), 0xe4df46d5};
    size_t n = hxtab_gt_build(b, base, at, src, desc);
    assert(n && n <= sizeof b && b[n-1] == 0xc3);
    assert(!memcmp(b + n - 9, GT_SITE_ORIG, 8));
    size_t body = n - GT_TAIL - GT_BODY - 3;
    assert(b[body + GT_JE + 1] + GT_JE + 2 == GT_BODY);
    for (size_t i = 0; i < 5; ++i) {
        size_t p = body + gt_at(GT_REL[i].off);
        assert(target(b + p, at + p + 4) == base + GT_REL[i].target);
    }
    size_t imm = body + gt_at(GT_STORE_END) - GT_IMM;
    assert(!memcmp(b + imm + 2, &desc, 8));
    assert(!memcmp(b + imm + 17, &desc.title, 8));
    assert(hxtab_gt_hook(h, base, at) && h[0] == 0xe8 && target(h + 1, base + GT_SITE + 5) == at);
    dump(b, n);
    /* The guard must bypass the entire game body on null cell or ready=0.
     * Only local branches execute, so this copy needs no game mappings. */
    void *rx = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(rx != MAP_FAILED);
    memcpy(rx, b, n);
    assert(!mprotect(rx, 4096, PROT_READ | PROT_EXEC));
    uint64_t context[0xdd0 / 8 + 1] = {0};
    assert(dormant(rx, context) == 1);
    context[0xdd0 / 8] = UINT64_C(1) << 48;
    assert(dormant(rx, context) == 0);
    assert(!munmap(rx, 4096));
    desc.page = 0x7a62ca2d;
    assert(!hxtab_gt_build(b, base, at, src, desc));
}

/* Store snapshots without disturbing condition codes. RDI points at the
 * fixture. The synthetic continuation contains no external references. */
struct snapshot {
    uint64_t rax, rdi, rsi, rdx, rcx, r8, r9, r10, r11, rbx, rbp, r12, r13, r14, r15, rsp, flags;
};
struct fixture {
    struct snapshot before, prior, after;
    uint64_t calls;
    void *entry;
};
_Static_assert(sizeof(struct snapshot) == 136 && offsetof(struct fixture, entry) == 416, "probe layout");
extern void invoke(struct fixture *, uint64_t);
extern const uint8_t probe_start[], probe_end[];

#define SNAP(offset) \
    "mov %rax," offset "+0(%rdi)\n mov %rdi," offset "+8(%rdi)\n" \
    "mov %rsi," offset "+16(%rdi)\n mov %rdx," offset "+24(%rdi)\n" \
    "mov %rcx," offset "+32(%rdi)\n mov %r8," offset "+40(%rdi)\n" \
    "mov %r9," offset "+48(%rdi)\n mov %r10," offset "+56(%rdi)\n" \
    "mov %r11," offset "+64(%rdi)\n mov %rbx," offset "+72(%rdi)\n" \
    "mov %rbp," offset "+80(%rdi)\n mov %r12," offset "+88(%rdi)\n" \
    "mov %r13," offset "+96(%rdi)\n mov %r14," offset "+104(%rdi)\n" \
    "mov %r15," offset "+112(%rdi)\n mov %rsp," offset "+120(%rdi)\n" \
    "pushfq\n popq " offset "+128(%rdi)\n"
__asm__(".text\n.globl invoke\ninvoke:\n"
        "sub $8,%rsp\n mov $0x1234ab,%eax\n mov $10,%r10d\n mov $11,%r11d\n"
        "mov $2,%edx\n mov $3,%ecx\n mov $8,%r8d\n mov $9,%r9d\n"
        "cmp $1,%edx\n stc\n"
        SNAP("0")
        "call *416(%rdi)\n"
        SNAP("272")
        "add $8,%rsp\n ret\n"
        ".globl probe_start,probe_end\nprobe_start:\n"
        SNAP("136")
        "pushfq\n incq 408(%rdi)\n popfq\n mov $0x7654321,%eax\n ret\nprobe_end:\n");
#undef SNAP

static void check(void *site, uint32_t hash, struct hx_text *hit) {
    struct fixture f = {.entry = site};
    invoke(&f, UINT64_C(0x1234567800000000) | hash);
    assert(f.calls == (hit ? 0 : 1));
    if (!hit) {
        f.prior.rsp += 8;
        assert(!memcmp(&f.before, &f.prior, sizeof f.before));
    }
    f.before.rax = hit ? (uintptr_t)hit : 0x7654321;
    assert(!memcmp(&f.before, &f.after, sizeof f.before));
}

static void live(struct hx_block *b, int chain, int cell) {
    uint8_t *page = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(page != MAP_FAILED);
    uint8_t *site = page + 512, *stub = page + 1024;
    uint64_t s = (uintptr_t)site, x = (uintptr_t)stub;
    struct hx_block *slot = NULL;
    struct hx_source src = {cell ? (uintptr_t)&slot : (uintptr_t)b, cell};
    b->ready = 0;
    tab(src);
    size_t plen = (uintptr_t)probe_end - (uintptr_t)probe_start;
    assert(plen && plen < 400);
    struct hx_exec foreign = {(uintptr_t)page, {0}};
    memcpy(page, probe_start, plen);
    memcpy(foreign.first, page, 5);
    if (chain) {
        assert(hxtab_gx_hook(site, s, foreign.va));
        memcpy(site + 5, GX_SITE_ORIG + 5, 3);
    } else {
        memcpy(site, GX_SITE_ORIG, 8);
        /* Undo the displaced frame before observing original arguments. */
        memcpy(site + 8, "\x41\x5e\x41\x5f\x5d", 5);
        memcpy(site + 13, probe_start, plen);
    }
    struct hx_route route = hxtab_gx_classify(s, site, x, &foreign, 1);
    assert(route.kind == (chain ? HX_GX_CHAIN : HX_GX_ORIG));
    assert(!hxtab_gx_build(stub, x, (struct hx_source){x, 1}, route));
    assert(!hxtab_gx_build(stub, x, src, (struct hx_route){HX_GX_CHAIN, x - UINT64_C(0x80000000)}));
    size_t n = hxtab_gx_build(stub, x, src, route);
    assert(n && n <= HX_GX_MAX && stub[n-5] == 0xe9);
    assert(target(stub + n - 4, x + n) == (chain ? foreign.va : s + 8));
    dump(stub, n);
    uint8_t tail[3];
    memcpy(tail, site + 5, 3);
    assert(hxtab_gx_hook(site, s, x) && target(site + 1, s + 5) == x);
    assert(!memcmp(site + 5, tail, 3));
    assert(mprotect(page, 4096, PROT_READ | PROT_EXEC) == 0);
    uint32_t key = b->entries[0].hash;
    b->ready = 1;
    if (cell) check(site, key, NULL);
    slot = b;
    b->ready = 0;
    check(site, key, NULL);
    b->ready = 1;
    b->count = 0;
    check(site, key, NULL);
    b->count = HX_LABEL_CAP + 1;
    check(site, key, NULL);
    b->count = HX_LABEL_CAP;
    b->version--;
    check(site, key, NULL);
    b->version++;
    for (unsigned i = 0; i < HX_LABEL_CAP; ++i) check(site, b->entries[i].hash, &b->entries[i].object);
    check(site, 0, NULL);
    assert(!munmap(page, 4096));
}

int main(int argc, char **argv) {
    assert(argc == 2);
    instructions = fopen(argv[1], "wb");
    assert(instructions);
    ranges();
    classification();
    staging();
    struct hx_block *block = mmap(NULL, sizeof *block, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(block != MAP_FAILED);
    catalog(block);
    for (int chain = 0; chain <= 1; ++chain)
        for (int cell = 0; cell <= 1; ++cell)
            live(block, chain, cell);
    assert(!munmap(block, sizeof *block));
    assert(!fclose(instructions));
    return 0;
}
