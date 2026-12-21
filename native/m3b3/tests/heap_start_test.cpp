// SPDX-License-Identifier: GPL-3.0-only
// Host model of module start's large blocks (lsfg_test.cpp): what they take from the kernel for the session. The thread
// test's 32 MiB stack used to stay; the compiler's first stack and the next large blocks then needed a third chunk.
// argv[1]: 0 = the stack kept (before), 1 = given back. argv[2]: the MiB expected from the kernel.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
struct lsfg_heap_space_t { size_t kernel, tails, freed, live, peak; int chunks; };
extern "C" {
void *lsfg_malloc(size_t);
void lsfg_free(void *);
bool lsfg_heap_probe(void);
void lsfg_heap_arena(void *, size_t);
void lsfg_heap_space(lsfg_heap_space_t *);
void lsfg_heap_mark(void);
static size_t g_kernel = 0;
int64_t sceKernelGetDirectMemorySize(void) { return INT64_C(0x309600000); }
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t n, size_t, int, int64_t *phys) { g_kernel += n; *phys = 0x4000; return 0; }
int32_t sceKernelMapDirectMemory(void **a, size_t n, int, int, int64_t, size_t)
{
    *a = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return *a == MAP_FAILED ? -1 : 0;
}
}
int main(int argc, char **argv)
{
    const bool back = argc > 1 && atoi(argv[1]);
    const size_t want = argc > 2 ? (size_t)atoi(argv[2]) : 0, M = 1u << 20;
    int bad = 0;
#define CHECK(c) do { if (!(c)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
    CHECK(lsfg_heap_probe());
    lsfg_free(lsfg_malloc(32 * M));         // the allocator's self-test
    void *stk = lsfg_malloc(32 * M);        // the thread test's stack
    void *big = lsfg_malloc(80 * M);        // the compile arena
    lsfg_heap_arena(big, 80 * M);
    if (back) lsfg_free(stk);
    CHECK(g_kernel == 144 * M);
    // the console's log by the reservation: 8 MiB left in one chunk, 32 in another, one freed block of 32: so about
    // 24 MiB of other blocks came before the first compile
    void *other = lsfg_malloc(24 * M);
    void *c1 = lsfg_malloc(32 * M);         // the first compile's stack
    CHECK(c1 && (!back || c1 == stk));
    lsfg_free(c1);
    void *c2 = lsfg_malloc(32 * M);
    CHECK(other && c2 && c2 != other);
    lsfg_heap_space_t s;
    lsfg_heap_mark();
    void *p = lsfg_malloc(4 * M);
    lsfg_free(p);
    lsfg_heap_space(&s);
    CHECK(s.live == (80 + 24 + 32 + (back ? 0 : 32)) * M && s.peak == s.live + 4 * M);
    lsfg_free(c2); lsfg_free(c2);           // a second free counts once
    lsfg_heap_space(&s);
    CHECK(s.live == (80 + 24 + (back ? 0 : 32)) * M && s.kernel == g_kernel && s.freed >= 32 * M);
    const size_t start = g_kernel;
    // later requests during a compile, past the chunks' ends: 16 MiB a time, not 64
    void *c3 = lsfg_malloc(32 * M);
    void *h[4];
    for (auto &x : h) { x = lsfg_malloc(7 * M); CHECK(x); memset(x, 1, 64); }
    printf("%s: %zu MiB from the kernel at start, %zu after 28 MiB more held during a compile\n",
           back ? "stack given back" : "stack kept", start / M, g_kernel / M);
    lsfg_free(c3);
    CHECK(!want || start == want * M);
    return bad != 0;
}
