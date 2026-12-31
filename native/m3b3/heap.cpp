/* heap.cpp - M3c: override the module allocator so LARGE allocations (the driver's
 * 32 MB shader-compiler stack, ps5vk_pipeline.c PS5VK_COMPILE_STACK_BYTES) come
 * from GPU direct memory instead of the anonymous-mmap heap. In the game the
 * anonymous heap is tight (a 20 MB anonymous mmap fails) but direct memory has
 * >1 GiB free, and the driver already uses it for every GPU buffer. Without this
 * the compiler's pthread stack falls back to the small caller stack and the
 * ACO/SPIR-V compiler overflows it -> SIGSEGV in vkCreateComputePipelines.
 *
 * Small allocations (< 256 KiB) keep going to the system allocator (libSceLibcInternal),
 * whose address the loader stores in the shared struct (fn_malloc/fn_free/...). */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sched.h>

#define LSFG_LARGE_MIN   (256u * 1024u)     /* >= this -> direct memory */
#define LSFG_CHUNK       (64u * 1024u * 1024u)
#define LSFG_DIRECT_TYPE 12
#define LSFG_DIRECT_PROT 0x33
#define LSFG_PAGE        0x4000u            /* PS5 page = 16 KiB */
#define LSFG_MAX_CHUNKS  12                 /* up to 768 MiB of large allocations */

extern "C" {
int64_t sceKernelGetDirectMemorySize(void);
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t, size_t, int, int64_t *);
int32_t sceKernelMapDirectMemory(void **, size_t, int, int, int64_t, size_t);
int32_t sceKernelMunmap(void *, size_t);
int32_t sceKernelReleaseDirectMemory(int64_t, size_t);
int32_t sceKernelAvailableDirectMemorySize(int64_t,int64_t,size_t,int64_t*,size_t*) __attribute__((weak));
}

/* system allocator, set once by lsfg_heap_init from the shared struct */
static void *(*g_malloc)(size_t) = nullptr;
static void (*g_free)(void *) = nullptr;
static void *(*g_calloc)(size_t, size_t) = nullptr;
static void *(*g_realloc)(void *, size_t) = nullptr;
static int (*g_posix_memalign)(void **, size_t, size_t) = nullptr;

extern "C" void lsfg_heap_init(void *(*m)(size_t), void (*f)(void *), void *(*c)(size_t, size_t),
                               void *(*r)(void *, size_t), int (*pm)(void **, size_t, size_t))
{
    g_malloc = m;
    g_free = f;
    g_calloc = c;
    g_realloc = r;
    g_posix_memalign = pm;
}

/* a bump allocator over direct-memory chunks. Large allocations are page-aligned
 * (pthread_attr_setstack needs it). A freed direct block goes back on a reuse list (best fit by its
 * capacity); chunk space itself is never returned.
 *
 * 2026-11-28 (13.00, run fg60-run2): the blocks used to be leaked on free. The driver mallocs and frees
 * a 32 MiB compiler stack for EVERY pipeline (ps5vk_pipeline.c PS5VK_COMPILE_STACK_BYTES), so 76
 * compiles wanted ~2.4 GiB of the 768 MiB cap: after ~24 the chunks were full (later compiles fell
 * back to a pthread-allocated stack), and the frame worker's 8 MiB stack then got NULL from both here
 * and the tight system heap -> "worker: stack 0 ... create -99", return 18, loop never armed. */
struct chunk { uint8_t *base; size_t size, used; int64_t phys; bool owned, spare, held; };
static int g_pending_chunks;
static bool g_reclaiming;
static chunk g_chunks[LSFG_MAX_CHUNKS];
static int g_nchunks = 0;

/* every direct block handed out: ptr, the size asked for (realloc copies that much), its capacity
 * (what it can be reused for) and whether it is free for reuse. A block must ALWAYS be recorded here:
 * free() of an unrecorded pointer goes to the system allocator, which must never see a direct block. */
#define LSFG_MAX_LARGE 512
struct large_rec { void *ptr; size_t size; size_t cap; bool freed, stack; };
static large_rec g_large[LSFG_MAX_LARGE];
static int g_nlarge = 0;

/* 2026-12-02 diagnostics: /data/ps5-heap.txt. A large request the direct chunks had no room for is written at once
 * (the process may not live to report it: on 13.00 the game closed inside the shader compiler when MOTION's resolve
 * grew), and lsfg_heap_dump() writes the chunks and the block table. No allocation and no formatting library here:
 * open / write / close only. At most 160 routine notes plus one record pressure warning. */
static int g_heap_notes = 0;
static char *put_s(char *o, const char *t)
{
    while (*t)
        *o++ = *t++;
    return o;
}
static char *put_u(char *o, unsigned long long v)
{
    char t[24];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *o++ = t[--n];
    return o;
}
static void heap_write(const char *b, size_t n, bool priority = false)
{
    int ticket = __atomic_load_n(&g_heap_notes, __ATOMIC_RELAXED);
    do {
        if (ticket >= 160 && !priority) return;
    } while (!__atomic_compare_exchange_n(&g_heap_notes, &ticket, ticket+1, false,
                                          __ATOMIC_RELAXED, __ATOMIC_RELAXED));
    const bool first = ticket == 0;
    const int fd = open("/data/ps5-framegen-logs/ps5-heap.txt", O_WRONLY | O_CREAT | (first ? O_TRUNC : O_APPEND), 0666);
    if (fd >= 0) {
        if (first) {
            char header[128];
#if defined(G6_EXTRAS) && !G6_EXTRAS
            char *o = put_s(header, "HelixFX 1.5.0 Slim session pid=");
#else
            char *o = put_s(header, "HelixFX 1.5.0 session pid=");
#endif
            o = put_u(o, getpid());
            o = put_s(o, " offsets relative to heap_write\n");
            (void)!write(fd, header, o-header);
        }
        (void)!write(fd, b, n);
        close(fd);
    }
}

/* the module allocates from several threads (its own, the driver's compile thread, the frame worker) */
static volatile int g_heap_lock = 0;
static void heap_lock(void)
{
    unsigned spins = 0;
    while (__atomic_exchange_n(&g_heap_lock, 1, __ATOMIC_ACQUIRE)) {
        if (!(++spins & 255u))
            sched_yield();
#if defined(__x86_64__) || defined(__i386__)
        __asm__ volatile("pause");
#elif defined(__aarch64__) || defined(__arm__)
        __asm__ volatile("yield");
#else
        __atomic_signal_fence(__ATOMIC_ACQUIRE);
#endif
    }
}
static bool g_records_warned;
static void heap_unlock(void)
{
    const bool warn = !g_records_warned && g_nlarge + g_pending_chunks >= 384;
    if (warn) g_records_warned = true;
    __atomic_store_n(&g_heap_lock, 0, __ATOMIC_RELEASE);
    if (warn) {
        static const char msg[] = "heap: at least 384 of 512 large allocation records reserved\n";
        heap_write(msg, sizeof msg - 1, true); /* independent of the ordinary note cap */
    }
}

/* diagnostics: how the kernel answered the chunk requests (13.00 under the backport shim: the 64 MiB
 * type-12 chunks appear never to allocate late from the module's thread - see lsfg_heap_stats) */
static int32_t g_kernel_alloc_rc = 0, g_kernel_map_rc = 0;
static int g_kernel_tries = 0;

/* what the live large blocks ask for now, and the most since lsfg_heap_mark (a load's own peak) */
static size_t g_live = 0, g_live_peak = 0;
static void live_add(size_t size)
{
    g_live += size;
    if (g_live > g_live_peak)
        g_live_peak = g_live;
}
static void *record_new(void *p, size_t size)
{
    live_add(size);
    g_large[g_nlarge].ptr = p;
    g_large[g_nlarge].size = size;
    g_large[g_nlarge].cap = size;
    g_large[g_nlarge].freed = g_large[g_nlarge].stack = false;
    g_nlarge++;
    return p;
}

/* 2026-12-14 (F4t, fsr4/fsr4_f4t.inc): the hold, while LSFG is built beside FSR4 in the middle of a session. On a
 * base PS5 there the kernel has ~72 MiB free - a new 64 MiB chunk would leave the game ~8 (the first console run of
 * F4t closed the game in the middle of that build). While held: a new chunk is the request's own size (whole MiB), and
 * only while the chunks taken so held stay within the hold's budget - past it the request goes on as if the chunks
 * were all taken (the system heap, noted in /data/ps5-framegen-logs/ps5-heap.txt); and a request under the compiler
 * stack's size takes no freed block of that size or more, which the next compile's 32 MiB stack needs. Counted for
 * the build's checks (lsfg_heap_hold_stats). Off by default: nothing changes for any other build or time. */
#define LSFG_HOLD_KEEP (32u * 1024u * 1024u) /* ps5vk_pipeline.c PS5VK_COMPILE_STACK_BYTES */
#define LSFG_HOLD_STEP (1024u * 1024u)
static volatile int g_hold = 0;
static size_t g_hold_budget = 0, g_hold_taken = 0; /* the kernel bytes held chunks may take, and took */
static unsigned long long g_hold_refused = 0;      /* new chunks the hold refused */
static size_t g_hold_refused_max = 0;              /* the largest request among them */

/* 2026-12-16 (F4W S0, THIET-KE-F4W-ONE-GEN.md 0.1): the first request under the compiler stack's size that took a freed
 * block of that size or more (outside the hold, which never gives it). The next compile then finds no stack block and
 * bumps a new one - with the second chunk full, a third 64 MiB chunk from the kernel ("E64"). Kept once (no behaviour
 * change): what asked, how much, from where (the caller's return address), the block it took and the chunks then; the
 * caller writes the note to ps5-heap.txt after the lock (heap_stack_note), lsfg_heap_stack_taken reads it back */
static size_t g_stack_taken = 0, g_stack_taken_cap = 0;
static const char *g_stack_taken_what = nullptr;
static const void *g_stack_taken_by = nullptr;
static int g_stack_taken_chunks = 0, g_stack_taken_scope = 0;
static int g_stack_note_due = 0;
static volatile int g_arena_scope = 0; /* the arena (below): > 0 while a pipeline is compiled (lsfg_heap_scope) */

/* a freed block handed out again */
static void *direct_take_locked(int i, size_t size, const char *what, const void *by)
{
    if (g_stack_taken == 0 && size < LSFG_HOLD_KEEP && g_large[i].cap >= LSFG_HOLD_KEEP) {
        g_stack_taken = size; /* F4W S0: once, the request that took the compiler stack's block */
        g_stack_taken_cap = g_large[i].cap;
        g_stack_taken_what = what;
        g_stack_taken_by = by;
        g_stack_taken_chunks = g_nchunks;
        g_stack_taken_scope = __atomic_load_n(&g_arena_scope, __ATOMIC_ACQUIRE);
        g_stack_note_due = 1;
    }
    g_large[i].freed = false;
    g_large[i].size = size;
    live_add(size);
    return g_large[i].ptr;
}

// Bounded stack protection adapted from upstream 6e95586.
static size_t g_spare_bytes;
static int g_spare_chunks;
static size_t da_own_need(size_t size, size_t align)
{
    const size_t pad = align > LSFG_PAGE ? align : 0;
    if (size > SIZE_MAX - pad - (LSFG_HOLD_STEP - 1)) return 0;
    return (size + pad + LSFG_HOLD_STEP - 1) / LSFG_HOLD_STEP * LSFG_HOLD_STEP;
}
static size_t da_spare_locked(size_t own)
{
    const size_t need = own < (4u << 20) ? (4u << 20) : own;
    return g_spare_chunks < 4 && need <= LSFG_HOLD_KEEP - g_spare_bytes ? need : 0;
}
extern "C" size_t lsfg_heap_spared(int *chunks)
{
    heap_lock();
    if (chunks) *chunks = g_spare_chunks;
    size_t bytes = g_spare_bytes;
    heap_unlock();
    return bytes;
}
extern "C" int lsfg_heap_stack_ready(void)
{
    heap_lock();
    int ready = 0;
    for (int i=0; i<g_nlarge; ++i)
        if ((g_large[i].freed && g_large[i].cap >= LSFG_HOLD_KEEP) ||
            (g_large[i].stack && g_large[i].size == LSFG_HOLD_KEEP)) ready = 1;
    for (int i=0; i<g_nchunks; ++i)
        if (g_chunks[i].size - g_chunks[i].used >= LSFG_HOLD_KEEP) ready = 1;
    heap_unlock();
    return ready;
}
static char *put_x(char *, unsigned long long);
static char *heap_free_note(char *o)
{
    size_t big = 0, sum = 0;
    const int64_t end = sceKernelGetDirectMemorySize();
    if (!sceKernelAvailableDirectMemorySize || end <= 0) return put_s(o, "unknown");
    struct span { int64_t lo, hi; };
    span st[32];
    int sp = 0, calls = 0;
    st[sp++] = {0, end};
    while (sp > 0 && calls < 129) {
        const span x = st[--sp];
        if (x.hi - x.lo < (int64_t)LSFG_PAGE) continue;
        ++calls;
        int64_t at = 0; size_t n = 0;
        if (sceKernelAvailableDirectMemorySize(x.lo, x.hi, LSFG_PAGE, &at, &n) || !n) continue;
        if (at < x.lo || at >= x.hi || n > (size_t)(x.hi - at)) break;
        if (n > big) big = n;
        sum += n;
        span lo = {x.lo, at}, hi = {at + (int64_t)n, x.hi};
        if (lo.hi - lo.lo < hi.hi - hi.lo) { span t = lo; lo = hi; hi = t; }
        if (sp > 30) break;
        if (lo.lo < lo.hi) st[sp++] = lo;
        if (hi.lo < hi.hi) st[sp++] = hi;
    }
    return put_u(put_s(put_u(o,big),"/"),sum);
}
// A failed release retains the physical extent for reclaim, never for suballocation.
static void heap_credit_locked(const chunk &ch)
{
    if (ch.spare) { g_spare_bytes -= ch.size; --g_spare_chunks; }
    if (ch.held) g_hold_taken -= ch.size;
}

/* Reserve the record and budget before dropping the lock. No array pointers
 * or indices survive the kernel calls. Returns with the lock reacquired. */
static chunk *heap_grow_locked(size_t need, bool spare, bool held, const void *by)
{
    chunk pending = {nullptr, need, 0, -1, true, spare, held};
    ++g_pending_chunks;
    if (spare) { g_spare_bytes += need; ++g_spare_chunks; }
    if (held) g_hold_taken += need;
    ++g_kernel_tries;
    heap_unlock();

    char note[320], *o = note;
    const bool log = __atomic_load_n(&g_heap_notes, __ATOMIC_RELAXED) < 160;
    if (log) {
        o = put_x(put_s(o,"heap: caller offset="),(uintptr_t)by-(uintptr_t)&heap_write);
        o = put_u(put_s(o," chunk="),need);
        o = heap_free_note(put_s(o," largest/sum before="));
    }
    const int32_t alloc = sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), need,
                                                        LSFG_PAGE, LSFG_DIRECT_TYPE, &pending.phys);
    void *addr = nullptr;
    const int32_t map = alloc ? 0 : sceKernelMapDirectMemory(&addr, need, LSFG_DIRECT_PROT, 0,
                                                             pending.phys, LSFG_PAGE);
    if (map) addr = nullptr;
    const bool retained = !alloc && !addr && sceKernelReleaseDirectMemory(pending.phys, need);
    if (log) {
        o = heap_free_note(put_s(o," after="));
        o = put_s(o, addr ? " OK\n" : retained ? " rollback failed, retained physical extent\n" : " FAILED\n");
        heap_write(note,o-note);
    }

    heap_lock();
    --g_pending_chunks;
    g_kernel_alloc_rc = alloc;
    g_kernel_map_rc = map;
    if (!addr && !retained) {
        heap_credit_locked(pending);
        return nullptr;
    }
    pending.base = (uint8_t *)addr;
    if (!addr) pending.used = need;
    g_chunks[g_nchunks++] = pending;
    return addr ? &g_chunks[g_nchunks-1] : nullptr;
}

static void *direct_alloc_locked(size_t size, size_t align, const char *what, const void *by)
{
    if (size == 0)
        size = 1;
    if (align < sizeof(void *))
        align = sizeof(void *);
    if ((align & (align - 1)) != 0)
        return nullptr;
    const size_t own = da_own_need(size, align);
    if (!own) return nullptr;
    const bool held = __atomic_load_n(&g_hold, __ATOMIC_ACQUIRE) != 0;
    /* 1. a freed block that fits (best fit, so an 8 MiB request leaves a 32 MiB block alone) */
    int best = -1;
    int kept = -1;
#if defined(G6_HEAP_KEEP_STACK) && G6_HEAP_KEEP_STACK
    /* 2026-12-19 (models loaded from files): the ONLY freed block of the compiler stack's size stays for the compiler
     * outside the hold too. The driver's copy of a shader of 256 KiB or more took it, the compile of that very shader
     * then had no stack block, and the kernel gave one more chunk that never goes back. Such a request takes the end of
     * a chunk, else a new chunk of 16 MiB, and the stack's block only when the kernel has none (below). */
    if (!held && size < LSFG_HOLD_KEEP) {
        int n = 0;
        for (int i = 0; i < g_nlarge; i++)
            if (g_large[i].freed && g_large[i].cap >= LSFG_HOLD_KEEP)
                n++, kept = i;
        if (n != 1 || ((uintptr_t)g_large[kept].ptr & (align - 1)) != 0)
            kept = -1;
    }
#endif
    for (int i = 0; i < g_nlarge; i++) {
        const large_rec *r = &g_large[i];
        if (i == kept)
            continue;
        if (held && size < LSFG_HOLD_KEEP && r->cap >= LSFG_HOLD_KEEP)
            continue; /* the hold: the compiler stack's block stays for the compiler */
        if (r->freed && r->cap >= size && ((uintptr_t)r->ptr & (align - 1)) == 0 &&
            (best < 0 || r->cap < g_large[best].cap))
            best = i;
    }
    if (best >= 0)
        return direct_take_locked(best, size, what, by);
    /* 2. new space - only while it can be recorded */
    if (g_nlarge + g_pending_chunks >= LSFG_MAX_LARGE)
        return kept >= 0 ? direct_take_locked(kept, size, what, by) : nullptr;
    for (int i = 0; i < g_nchunks; i++) {
        /* align the ADDRESS, not the offset: the mapped base is only 16 KiB-aligned, so a 2 MiB
         * request needs base+off aligned (the old code aligned off alone and broke the contract) */
        if (!g_chunks[i].base) continue;
        size_t off = g_chunks[i].used;
        if (off > SIZE_MAX - (align - 1)) continue;
        const size_t mis = ((uintptr_t)g_chunks[i].base + off) & (align - 1);
        if (mis)
            off += align - mis;
        if (off <= g_chunks[i].size && size <= g_chunks[i].size - off) {
            void *p = g_chunks[i].base + off;
            g_chunks[i].used = off + size;
            return record_new(p, size);
        }
    }
    if (g_nchunks + g_pending_chunks >= LSFG_MAX_CHUNKS)
        return kept >= 0 ? direct_take_locked(kept, size, what, by) : nullptr;
    size_t minimum = LSFG_CHUNK;
#if (defined(G6_F4_EXTERNAL) && G6_F4_EXTERNAL) || (defined(G6_HEAP_KEEP_STACK) && G6_HEAP_KEEP_STACK)
    // The comparison run exhausted the startup chunks and retained 61 MiB of
    // one more. Limit the first two expansions after the start (the start is
    // two chunks since the thread test's stack is given back, lsfg_test.cpp).
    // Later growth is unchanged. The hold has its own policy below.
    if (!held && (g_nchunks == 2 || g_nchunks == 3) && size <= 16u * 1024u * 1024u &&
        align <= LSFG_PAGE)
        minimum = 16u * 1024u * 1024u;
#endif
    size_t need = size + (align > LSFG_PAGE ? align : 0);
    if (need < minimum) need = minimum;
    if (kept >= 0 && !(need = da_spare_locked(own)))
        return direct_take_locked(kept, size, what, by);
    if (held) {
        /* the hold: a chunk of the request's own size (whole MiB, with room for its alignment), within the budget */
        need = own;
        if (g_hold_taken > g_hold_budget || need > g_hold_budget - g_hold_taken) {
            g_hold_refused++;
            if (size > g_hold_refused_max)
                g_hold_refused_max = size;
            return nullptr;
        }
    }
    need = (need + LSFG_PAGE - 1) & ~(size_t)(LSFG_PAGE - 1);
    chunk *ch = heap_grow_locked(need, kept >= 0, held, by);
    if (!ch) {
        if (kept >= 0 && !__atomic_load_n(&g_hold, __ATOMIC_ACQUIRE))
            for (int i = 0; i < g_nlarge; ++i)
                if (g_large[i].freed && g_large[i].cap >= LSFG_HOLD_KEEP &&
                    !((uintptr_t)g_large[i].ptr & (align - 1)))
                    return direct_take_locked(i, size, what, by);
        return nullptr;
    }
    size_t off = 0;
    const size_t mis = (uintptr_t)ch->base & (align - 1);
    if (mis)
        off = align - mis;
    if (off > need || size > need - off) return nullptr;
    void *p = ch->base + off;
    ch->used = off + size;
    return record_new(p, size);
}

/* F4t: the hold on, with the kernel bytes its chunks may take in all (0: none) - or off; and what it refused and
 * took since the module started */
extern "C" void lsfg_heap_hold(int on, size_t budget)
{
    heap_lock();
    g_hold_budget = on ? g_hold_taken + budget : 0;
    __atomic_store_n(&g_hold, on ? 1 : 0, __ATOMIC_RELEASE);
    heap_unlock();
}
extern "C" void lsfg_heap_hold_stats(unsigned long long *refused, size_t *largest, size_t *taken)
{
    heap_lock();
    *refused = g_hold_refused;
    *largest = g_hold_refused_max;
    *taken = g_hold_taken;
    heap_unlock();
}
/* Only page-aligned direct allocations can serve the compiler stack. Ignore
 * detached mappings pending a kernel release retry. */
static size_t stack_room_locked(size_t *tail)
{
    size_t room = 0, t = 0;
    for (int i = 0; i < g_nlarge; ++i)
        if (g_large[i].freed && !((uintptr_t)g_large[i].ptr & (LSFG_PAGE - 1)) && g_large[i].cap > room)
            room = g_large[i].cap;
    for (int i = 0; i < g_nchunks; ++i) {
        const chunk &ch = g_chunks[i];
        if (!ch.base) continue;
        const size_t pad = (-(uintptr_t)(ch.base + ch.used)) & (LSFG_PAGE - 1);
        const size_t left = ch.size - ch.used;
        if (left > pad && left - pad > t) t = left - pad;
    }
    if (tail) *tail = t;
    return room > t ? room : t;
}
extern "C" size_t lsfg_heap_room(size_t *tail, int *chunks)
{
    heap_lock();
    const size_t room = stack_room_locked(tail);
    if (chunks) *chunks = g_nchunks;
    heap_unlock();
    return room;
}
/* F4W S0: the request that took the compiler stack's block (0: none yet this session); *cap: the block's capacity */
extern "C" size_t lsfg_heap_stack_taken(size_t *cap)
{
    heap_lock();
    const size_t n = g_stack_taken;
    if (cap)
        *cap = g_stack_taken_cap;
    heap_unlock();
    return n;
}
static char *put_x(char *o, unsigned long long v)
{
    static const char hx[] = "0123456789abcdef";
    char t[20];
    int n = 0;
    do {
        t[n++] = hx[v & 15u];
        v >>= 4;
    } while (v);
    o = put_s(o, "0x");
    while (n)
        *o++ = t[--n];
    return o;
}
/* F4W S0: the one note, written once its request has its block (outside the lock: open / write / close only) */
static void heap_stack_note(void)
{
    heap_lock();
    const int due = g_stack_note_due;
    g_stack_note_due = 0;
    const size_t size = g_stack_taken, cap = g_stack_taken_cap;
    const char *const what = g_stack_taken_what ? g_stack_taken_what : "?";
    const void *const by = g_stack_taken_by;
    const int chunks = g_stack_taken_chunks, scope = g_stack_taken_scope;
    heap_unlock();
    if (!due || __atomic_load_n(&g_heap_notes, __ATOMIC_RELAXED) >= 160)
        return;
    char b[320];
    char *o = b;
    o = put_s(o, "heap: the 32 MiB stack block was taken by a request of ");
    o = put_u(o, size);
    o = put_s(o, " bytes (");
    o = put_s(o, what);
    o = put_s(o, " from ");
    o = put_x(o, (unsigned long long)(uintptr_t)by);
    o = put_s(o, scope > 0 ? ", inside a pipeline compile" : ", outside a pipeline compile");
    o = put_s(o, "; block ");
    o = put_u(o, cap >> 10);
    o = put_s(o, " KiB, module heap ");
    o = put_u(o, (unsigned long long)chunks);
    o = put_s(o, " chunks): the next compile's stack has no freed block - with the chunks full it takes a new 64 MiB chunk");
    *o++ = (char)10;
    heap_write(b, (size_t)(o - b));
}

static void *direct_alloc(size_t size, size_t align, const char *what, const void *by)
{
    heap_lock();
    void *const p = direct_alloc_locked(size, align, what, by);
    const int note = g_stack_note_due;
    heap_unlock();
    if (note)
        heap_stack_note();
    return p;
}

/* requests passed to the system heap (calls, bytes asked for - not what is live), and one it refused */
static volatile unsigned long long g_sys_calls = 0, g_sys_bytes = 0;
static void heap_small(const char *what, size_t size)
{
    if (__atomic_load_n(&g_heap_notes, __ATOMIC_RELAXED) >= 160)
        return;
    char b[200];
    char *o = b;
    o = put_s(o, "SYSTEM HEAP REFUSED ");
    o = put_s(o, what);
    o = put_s(o, " ");
    o = put_u(o, size);
    o = put_s(o, " bytes (after ");
    o = put_u(o, g_sys_calls);
    o = put_s(o, " calls, ");
    o = put_u(o, g_sys_bytes >> 10);
    o = put_s(o, " KiB asked for in all)");
    *o++ = (char)10;
    heap_write(b, (size_t)(o - b));
}

/* a large request with no room in the chunks: what was asked, what the system heap answered, and the chunks' state */
static void heap_note(const char *what, size_t size, int sys_tried, const void *sys)
{
    static int stacks = 0;
    if (__atomic_load_n(&g_heap_notes, __ATOMIC_RELAXED) >= 160 || (size == 32u * 1024u * 1024u && ++stacks > 3))
        return;
    char b[320];
    char *o = b;
    heap_lock();
    size_t used = 0, total = 0, free_blocks = 0, free_max = 0;
    for (int i = 0; i < g_nchunks; i++)
        used += g_chunks[i].used, total += g_chunks[i].size;
    for (int i = 0; i < g_nlarge; i++)
        if (g_large[i].freed) {
            free_blocks++;
            if (g_large[i].cap > free_max)
                free_max = g_large[i].cap;
        }
    const int blocks = g_nlarge, chunks = g_nchunks;
    heap_unlock();
    o = put_s(o, what);
    o = put_s(o, " ");
    o = put_u(o, size);
    o = put_s(o, " bytes: no room in the chunks");
    o = put_s(o, !sys_tried ? " -> NULL (no system fallback)" : (sys ? " -> the system heap gave it" : " -> the system heap: NULL"));
    o = put_s(o, " | chunks ");
    o = put_u(o, (unsigned long long)chunks);
    o = put_s(o, ", used ");
    o = put_u(o, used >> 10);
    o = put_s(o, " of ");
    o = put_u(o, total >> 10);
    o = put_s(o, " KiB, blocks ");
    o = put_u(o, (unsigned long long)blocks);
    o = put_s(o, ", free ");
    o = put_u(o, free_blocks);
    o = put_s(o, " (largest ");
    o = put_u(o, free_max >> 10);
    o = put_s(o, " KiB)");
    *o++ = (char)10;
    heap_write(b, (size_t)(o - b));
}

static void lsfg_heap_arena_line(const char *title); /* below: the arena's state */
/* the chunks and every block (KiB; f = free for reuse), under a title */
extern "C" void lsfg_heap_dump(const char *title)
{
    static char b[8192];
    static volatile int busy = 0;
    if (__atomic_exchange_n(&busy, 1, __ATOMIC_ACQUIRE))
        return;
    char *o = b;
    o = put_s(o, "-- ");
    o = put_s(o, title);
    o = put_s(o, ": ");
    heap_lock();
    for (int i = 0; i < g_nchunks; i++) {
        o = put_s(o, "chunk ");
        o = put_u(o, g_chunks[i].used >> 10);
        o = put_s(o, "/");
        o = put_u(o, g_chunks[i].size >> 10);
        o = put_s(o, " KiB; ");
    }
    o = put_s(o, "system heap calls ");
    o = put_u(o, g_sys_calls);
    o = put_s(o, " for ");
    o = put_u(o, g_sys_bytes >> 10);
    o = put_s(o, " KiB; kernel tries ");
    o = put_u(o, (unsigned long long)g_kernel_tries);
    o = put_s(o, "; blocks:");
    for (int i = 0; i < g_nlarge && o < b + sizeof(b) - 64; i++) {
        o = put_s(o, " ");
        o = put_u(o, g_large[i].cap >> 10);
        if (g_large[i].freed)
            o = put_s(o, "f");
        else if (g_large[i].size != g_large[i].cap) {
            o = put_s(o, "(");
            o = put_u(o, g_large[i].size >> 10);
            o = put_s(o, ")");
        }
    }
    heap_unlock();
    *o++ = (char)10;
    heap_write(b, (size_t)(o - b));
    lsfg_heap_arena_line(title);
    __atomic_store_n(&busy, 0, __ATOMIC_RELEASE);
}

/* the record of a direct block (live or freed), or -1 for a system-heap pointer */
static int find_direct_locked(const void *p)
{
    for (int i = 0; i < g_nlarge; i++)
        if (g_large[i].ptr == p)
            return i;
    return -1;
}

/* a LIVE direct block, and the size it was asked for */
static bool is_direct(const void *p, size_t *size_out)
{
    heap_lock();
    const int i = find_direct_locked(p);
    const bool live = i >= 0 && !g_large[i].freed;
    if (live && size_out)
        *size_out = g_large[i].size;
    heap_unlock();
    return live;
}

/* for the module's logs: kernel chunk attempts, chunks held, the last kernel rcs, blocks recorded */
extern "C" void lsfg_heap_stats(int *tries, int *chunks, int32_t *alloc_rc, int32_t *map_rc, int *records)
{
    heap_lock();
    *tries = g_kernel_tries;
    *chunks = g_nchunks;
    *alloc_rc = g_kernel_alloc_rc;
    *map_rc = g_kernel_map_rc;
    *records = g_nlarge;
    heap_unlock();
}

/* 2026-12-01: when the kernel gives this heap no 64 MiB chunk (13.00 under the backport shim: "kernel chunk tries N,
 * chunks held 0"), every driver shader compile asked for its 32 MiB stack in vain and ran on the calling thread's own
 * stack (ps5vk_pipeline.c's last fallback, whose handler catches no stack overflow). Deep enough for LSFG's and
 * MOTION's shaders; FSR3's largest resolve took the game down inside the compiler. module_start probes for a kernel
 * chunk before it hands the device-memory pool to the driver, and on a no gives the heap the pool's last 64 MiB
 * (CPU-cached type 12, CPU read/write) - the compile stacks then come from here, freed and reused per compile. */
extern "C" bool lsfg_heap_probe(void)
{
    heap_lock();
    bool ok = false;
    for (int i=0; i<g_nchunks; ++i) ok |= g_chunks[i].base != nullptr;
    if (!ok && g_nchunks + g_pending_chunks < LSFG_MAX_CHUNKS)
        ok = heap_grow_locked(LSFG_CHUNK, false, false, __builtin_return_address(0)) != nullptr;
    heap_unlock();
    return ok;
}
extern "C" void lsfg_heap_add_chunk(void *base, size_t size)
{
    heap_lock();
    if (base && size && g_nchunks + g_pending_chunks < LSFG_MAX_CHUNKS)
        g_chunks[g_nchunks++] = {(uint8_t *)base, size, 0, -1, false, false, false};
    heap_unlock();
}

/* this heap's own state, for the memory lines (fsr4/fsr4_f4.inc). kernel: the chunks, held for the session; tails:
 * their unused ends; freed: blocks waiting for reuse; live / peak: what the live large blocks ask for, now and at the
 * most since the last mark. kernel = tails + freed + live + what reuse and alignment leave over: parts of one number */
struct lsfg_heap_space_t { size_t kernel, tails, freed, live, peak; int chunks; };
extern "C" void lsfg_heap_space(lsfg_heap_space_t *s)
{
    *s = {};
    heap_lock();
    for (int i = 0; i < g_nchunks; i++) {
        s->kernel += g_chunks[i].size;
        s->tails += g_chunks[i].size - g_chunks[i].used;
    }
    for (int i = 0; i < g_nlarge; i++)
        if (g_large[i].freed)
            s->freed += g_large[i].cap;
    s->live = g_live;
    s->peak = g_live_peak;
    s->chunks = g_nchunks;
    heap_unlock();
}
extern "C" void lsfg_heap_mark(void)
{
    heap_lock();
    g_live_peak = g_live;
    heap_unlock();
}

/* free a direct block for reuse; false = not ours (a system-heap pointer) */
static bool direct_free(void *p)
{
    heap_lock();
    const int i = find_direct_locked(p);
    if (i >= 0 && !g_large[i].freed) { /* a second free of the same block stays a no-op */
        if (g_large[i].size == LSFG_HOLD_KEEP) g_large[i].stack = true;
        g_large[i].freed = true;
        g_live -= g_large[i].size;
    }
    heap_unlock();
    return i >= 0;
}

/* Turn an available tail into a protected reusable block before shader
 * uploads. Never fall back to malloc on the game heap. */
extern "C" int lsfg_heap_prime_stack(int allow_growth)
{
    heap_lock();
    const bool fits = stack_room_locked(nullptr) >= LSFG_HOLD_KEEP;
    const bool grow = allow_growth && g_nchunks == 1 && !g_pending_chunks;
    void *p = (fits || grow) && !g_hold
        ? direct_alloc_locked(LSFG_HOLD_KEEP, LSFG_PAGE, "LSFG stack", __builtin_return_address(0)) : nullptr;
    heap_unlock();
    return p && direct_free(p);
}

/* ---- the arena: the module's own small blocks while a shader is compiled (2026-12-02) ----
 * Small allocations go to the game's own heap (above), and in the game that heap is nearly full: on a PS5 Pro 13.00 it
 * refused a 6,848-byte request in the middle of compiling MOTION's resolve once that shader had grown from 12,958 to
 * 15,981 words (/data/ps5-heap.txt: "SYSTEM HEAP REFUSED"), and Mesa does not check - the game closed in
 * nir_opt_copy_prop_vars. Every compile before had fitted in what the game happened to leave free. So while a compile
 * runs (lsfg_heap_scope: LSFG's, MOTION's, FSR3's and the sharpening pass's pipelines; LSFG's since 2026-12-03) small
 * blocks come from an arena of our own instead: the 32 MiB stack of module_start's thread test, which was never freed or
 * used again. Outside a scope nothing changes; a block is recognised by its address whoever frees it, and whenever.
 * Size classes (16-byte steps to 1 KiB, then four an octave), a free list each, new blocks cut from the top; no
 * splitting or joining - a compile's blocks all come back at its end and the next one asks for the same sizes. With
 * no room left the request goes to the system heap as before. */
#define ARENA_CLASSES 100
#define ARENA_MAGIC 0xA7E4u
struct arena_hdr { uint32_t cap; uint16_t cls; uint16_t magic; uint64_t pad; }; /* 16 bytes: blocks stay 16-aligned */
static uint8_t *g_arena_base = nullptr;
static size_t g_arena_size = 0, g_arena_used = 0, g_arena_live = 0, g_arena_live_peak = 0;
static void *g_arena_free[ARENA_CLASSES];
/* g_arena_scope: above, with the F4W S0 note that reads it */
static unsigned long long g_arena_allocs = 0, g_arena_full = 0;
static unsigned long long g_arena_full_bytes = 0; /* what the requests it had no room for asked for, in all */
static size_t g_arena_full_max = 0;               /* and the largest of them */

static uint32_t arena_class(size_t size, size_t *cap)
{
    if (size <= 1024) {
        const size_t k = size ? (size + 15) >> 4 : 1;
        *cap = k << 4;
        return (uint32_t)k; /* 1..64 */
    }
    const unsigned msb = 63u - (unsigned)__builtin_clzll((unsigned long long)(size - 1)); /* 10..17 */
    const size_t step = (size_t)1 << (msb - 2);
    const size_t c = (size + step - 1) & ~(step - 1);
    *cap = c;
    return 64u + (msb - 10u) * 4u + (uint32_t)((c >> (msb - 2)) - 4u); /* 65..96 */
}
static bool arena_on(void)
{
    return g_arena_base != nullptr && __atomic_load_n(&g_arena_scope, __ATOMIC_ACQUIRE) > 0;
}
static void *arena_alloc(size_t size)
{
    size_t cap = 0;
    const uint32_t cls = arena_class(size, &cap);
    heap_lock();
    void *p = g_arena_free[cls];
    if (p)
        g_arena_free[cls] = *(void **)p;
    else if (g_arena_used + cap + sizeof(arena_hdr) <= g_arena_size) {
        arena_hdr *const h = (arena_hdr *)(g_arena_base + g_arena_used);
        g_arena_used += cap + sizeof(arena_hdr);
        h->cap = (uint32_t)cap;
        h->cls = (uint16_t)cls;
        h->magic = ARENA_MAGIC;
        h->pad = 0;
        p = h + 1;
    } else {
        /* 2026-12-03: no room left at the top - a free block of a larger class instead (no splitting: the rest of it
         * idles until the block comes back to its own list), at most 4x the request (+ 4 KiB) so small requests do
         * not eat the big blocks. The compile's live blocks peaked far below the arena (main 9a55b84 on a Pro: 18.8 of
         * 32 MiB) while the top ran out through blocks of other sizes: 34086 requests went to the system heap - v0.8
         * had 0, and the game's heap running out was v0.8's start-up crash on a base PS5. */
        for (int pass = 0; pass < 2 && !p; pass++) /* then, last before the system heap, any larger free block */
        for (uint32_t c = cls + 1; c < ARENA_CLASSES && !p; c++) {
            void *const b = g_arena_free[c];
            if (!b)
                continue;
            const size_t bcap = ((const arena_hdr *)b - 1)->cap;
            if (pass == 0 && bcap > 4 * cap + 4096)
                break;
            g_arena_free[c] = *(void **)b;
            p = b;
            cap = bcap;
        }
    }
    if (p) {
        g_arena_allocs++;
        g_arena_live += cap;
        if (g_arena_live > g_arena_live_peak)
            g_arena_live_peak = g_arena_live;
    } else {
        g_arena_full++;
        g_arena_full_bytes += size;
        if (size > g_arena_full_max)
            g_arena_full_max = size;
    }
    heap_unlock();
    return p;
}
/* the block's capacity if p is one of the arena's, else 0 */
static size_t arena_cap(const void *p)
{
    const uint8_t *const q = (const uint8_t *)p;
    if (!g_arena_base || q < g_arena_base + sizeof(arena_hdr) || q >= g_arena_base + g_arena_size ||
        ((uintptr_t)q & 15u) != 0)
        return 0;
    const arena_hdr *const h = (const arena_hdr *)q - 1;
    return h->magic == ARENA_MAGIC && h->cls < ARENA_CLASSES ? h->cap : 0;
}
static bool arena_free(void *p)
{
    const size_t cap = arena_cap(p);
    if (!cap)
        return false;
    const uint32_t cls = ((const arena_hdr *)p - 1)->cls;
    heap_lock();
    *(void **)p = g_arena_free[cls];
    g_arena_free[cls] = p;
    g_arena_live -= cap;
    heap_unlock();
    return true;
}
/* the bytes the requests it had no room for asked for (they went to the system heap), and the largest */
extern "C" void lsfg_heap_arena_misses(unsigned long long *bytes, size_t *largest)
{
    heap_lock();
    *bytes = g_arena_full_bytes;
    *largest = g_arena_full_max;
    heap_unlock();
}
/* module_start hands over a block nobody else uses (its thread test's stack) */
extern "C" void lsfg_heap_arena(void *base, size_t size)
{
    heap_lock();
    if (!g_arena_base && base && size >= (1u << 20) && ((uintptr_t)base & 15u) == 0) {
        g_arena_base = (uint8_t *)base;
        g_arena_size = size;
        g_arena_used = 0;
    }
    heap_unlock();
}

/* Reclaim 100%-empty kernel-owned direct-memory chunks (no live blocks and not holding the compile arena)
 * back to the PS5 kernel via sceKernelMunmap + sceKernelReleaseDirectMemory. Safe to call after shader
 * compilation or live FG build/teardown; returns bytes reclaimed. */
extern "C" size_t lsfg_heap_reclaim(void)
{
    size_t freed_bytes = 0;
    heap_lock();
    if (g_reclaiming) { heap_unlock(); return 0; }
    g_reclaiming = true;
    bool unmap_failed = false, release_failed = false;
    for (int i = g_nchunks - 1; i >= 0; i--) {
        chunk *ch = &g_chunks[i];
        if (!ch->owned || ch->phys < 0 || !ch->size) continue;
        if (ch->base) {
            uint8_t *const lo = ch->base;
            uint8_t *const hi = ch->base + ch->size;
            /* Never unmap a chunk holding the small-block compiler arena */
            if (g_arena_base && g_arena_base >= lo && g_arena_base < hi)
                continue;
            bool has_live = false;
            for (int j = 0; j < g_nlarge; j++) {
                const uint8_t *const p = (const uint8_t *)g_large[j].ptr;
                if (p >= lo && p < hi && !g_large[j].freed) {
                    has_live = true;
                    break;
                }
            }
            if (has_live)
                continue;
            /* Detach the empty mapping and its free list before unlocking.
             * Other growers only append while this reclaimer owns the index. */
            int dst = 0;
            for (int j = 0; j < g_nlarge; j++) {
                const uint8_t *const p = (const uint8_t *)g_large[j].ptr;
                if (p >= lo && p < hi)
                    continue;
                if (dst != j)
                    g_large[dst] = g_large[j];
                dst++;
            }
            g_nlarge = dst;
            ch->base = nullptr;
            ch->used = ch->size;
            const size_t size = ch->size;
            heap_unlock();
            const int rc = sceKernelMunmap(lo, size);
            heap_lock();
            if (rc) {
                ch->base = lo;
                ch->used = 0;
                unmap_failed = true;
                continue;
            }
        }
        const chunk pending = *ch;
        heap_unlock();
        const int rc = sceKernelReleaseDirectMemory(pending.phys, pending.size);
        heap_lock();
        if (rc) {
            release_failed = true;
            continue;
        }
        heap_credit_locked(pending);
        freed_bytes += ch->size;
        for (int k = i; k + 1 < g_nchunks; k++)
            g_chunks[k] = g_chunks[k + 1];
        g_nchunks--;
    }
    g_reclaiming = false;
    heap_unlock();
    static const char unmap_msg[] = "heap: unmap failed, mapping retained\n";
    static const char release_msg[] = "heap: release failed, retry on reclaim\n";
    if (unmap_failed) heap_write(unmap_msg,sizeof(unmap_msg)-1);
    if (release_failed) heap_write(release_msg,sizeof(release_msg)-1);
    return freed_bytes;
}
/* +1 before pipelines are built, -1 after: small blocks come from the arena in between (any thread) */
extern "C" void lsfg_heap_scope(int delta)
{
    __atomic_add_fetch(&g_arena_scope, delta, __ATOMIC_ACQ_REL);
}
extern "C" void lsfg_heap_arena_stats(size_t *size, size_t *used, size_t *live, size_t *peak, unsigned long long *allocs,
                                      unsigned long long *full)
{
    heap_lock();
    *size = g_arena_size;
    *used = g_arena_used;
    *live = g_arena_live;
    *peak = g_arena_live_peak;
    *allocs = g_arena_allocs;
    *full = g_arena_full;
    heap_unlock();
}

static void lsfg_heap_arena_line(const char *title)
{
    char b[256];
    char *o = b;
    heap_lock();
    const size_t size = g_arena_size, used = g_arena_used, live = g_arena_live, peak = g_arena_live_peak;
    const unsigned long long allocs = g_arena_allocs, full = g_arena_full;
    heap_unlock();
    o = put_s(o, "-- ");
    o = put_s(o, title);
    o = put_s(o, ": arena ");
    o = put_u(o, size >> 10);
    o = put_s(o, " KiB, cut ");
    o = put_u(o, used >> 10);
    o = put_s(o, ", live ");
    o = put_u(o, live >> 10);
    o = put_s(o, ", live peak ");
    o = put_u(o, peak >> 10);
    o = put_s(o, " KiB; ");
    o = put_u(o, allocs);
    o = put_s(o, " blocks handed out, ");
    o = put_u(o, full);
    o = put_s(o, " requests it had no room for");
    *o++ = (char)10;
    heap_write(b, (size_t)(o - b));
}

extern "C" void *malloc(size_t size)
{
    if (size >= LSFG_LARGE_MIN) {
        void *p = direct_alloc(size, LSFG_PAGE, "malloc", __builtin_return_address(0));
        if (p)
            return p;
        if (g_malloc) {
            void *q = g_malloc(size);
            heap_note("malloc", size, 1, q);
            return q;
        }
    } else if (arena_on()) {
        void *p = arena_alloc(size);
        if (p)
            return p;
    }
    if (g_malloc) {
        void *q = g_malloc(size);
        g_sys_calls++;
        g_sys_bytes += size;
        if (!q)
            heap_small("malloc", size);
        return q;
    }
    return direct_alloc(size, 16, "malloc", __builtin_return_address(0)); /* before lsfg_heap_init: serve from direct memory too */
}

extern "C" void free(void *p)
{
    if (!p)
        return;
    if (arena_free(p))
        return; /* back on its size class's list */
    if (direct_free(p))
        return; /* back on the reuse list */
    if (g_free)
        g_free(p);
}

extern "C" void *calloc(size_t n, size_t s)
{
    if (n && s > (size_t)-1 / n)
        return nullptr;
    const size_t total = n * s;
    if (total >= LSFG_LARGE_MIN) {
        void *p = direct_alloc(total, LSFG_PAGE, "calloc", __builtin_return_address(0));
        if (p) {
            memset(p, 0, total);
            return p;
        }
        heap_note("calloc", total, 0, nullptr);
        return nullptr;
    }
    if (arena_on()) {
        void *p = arena_alloc(total);
        if (p) {
            memset(p, 0, total ? total : 1);
            return p;
        }
    }
    if (g_calloc) {
        void *q = g_calloc(n, s);
        g_sys_calls++;
        g_sys_bytes += total;
        if (!q)
            heap_small("calloc", total);
        return q;
    }
    void *p = direct_alloc(total ? total : 1, 16, "calloc", __builtin_return_address(0));
    if (p)
        memset(p, 0, total ? total : 1);
    return p;
}

extern "C" void *realloc(void *p, size_t size)
{
    if (!p)
        return malloc(size);
    const size_t acap = arena_cap(p);
    if (acap) {
        if (size <= acap)
            return p; /* it fits where it is */
        void *q = malloc(size);
        if (q) {
            memcpy(q, p, acap);
            free(p);
        }
        return q;
    }
    size_t old = 0;
    if (is_direct(p, &old)) {
        void *q = malloc(size);
        if (q) {
            const size_t copy = old < size ? old : size;
            if (copy)
                memcpy(q, p, copy);
            free(p); /* the old block goes back on the reuse list (after the copy) */
        }
        return q;
    }
    if (g_realloc) {
        void *q = g_realloc(p, size);
        g_sys_calls++;
        g_sys_bytes += size;
        if (!q && size)
            heap_small("realloc", size);
        return q;
    }
    return nullptr;
}

extern "C" int posix_memalign(void **memptr, size_t alignment, size_t size)
{
    if (alignment < sizeof(void *))
        alignment = sizeof(void *);
    if ((alignment & (alignment - 1)) != 0)
        return 22; /* EINVAL */
    if (size >= LSFG_LARGE_MIN || !g_posix_memalign) {
        void *p = direct_alloc(size, alignment, "posix_memalign", __builtin_return_address(0));
        if (!p)
            return 12; /* ENOMEM */
        *memptr = p;
        return 0;
    }
    if (alignment <= 16 && arena_on()) {
        void *p = arena_alloc(size);
        if (p) {
            *memptr = p;
            return 0;
        }
    }
    const int rc = g_posix_memalign(memptr, alignment, size);
    g_sys_calls++;
    g_sys_bytes += size;
    if (rc != 0)
        heap_small("posix_memalign", size);
    return rc;
}

/* aligned_alloc/memalign in terms of posix_memalign (which routes large to direct memory) */
extern "C" void *aligned_alloc(size_t alignment, size_t size)
{
    void *p = nullptr;
    if (posix_memalign(&p, alignment, size) != 0)
        return nullptr;
    return p;
}

extern "C" void *memalign(size_t alignment, size_t size)
{
    return aligned_alloc(alignment, size);
}
