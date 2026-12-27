// SPDX-License-Identifier: GPL-3.0-only
// Host model of what repeated model loads do to heap.cpp's chunks (what it takes from the kernel is never given back).
// Sizes from the local bundles and packs. argv[1]: 1 = whole files held through the compiles, 0 = parts.
// argv[2]: the most the kernel may have given, MiB (0: only printed).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sys/mman.h>
extern "C" {
void *lsfg_malloc(size_t);
void lsfg_free(void *);
void lsfg_heap_init(void *(*)(size_t), void (*)(void *), void *(*)(size_t, size_t), void *(*)(void *, size_t), int (*)(void **, size_t, size_t));
size_t g_kernel = 0;
static size_t g_limit = (size_t)1 << 40;
int64_t sceKernelGetDirectMemorySize(void) { return INT64_C(0x355600000); }
int32_t sceKernelAllocateDirectMemory(int64_t, int64_t, size_t n, size_t, int, int64_t *phys)
{
    if (g_kernel + n > g_limit) return -1;
    g_kernel += n;
    *phys = 0x4000;
    return 0;
}
int32_t sceKernelMapDirectMemory(void **a, size_t n, int, int, int64_t, size_t)
{
    *a = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    return *a == MAP_FAILED ? -1 : 0;
}
}
static void *sys_malloc(size_t n) { return n >= (1u << 20) ? nullptr : std::malloc(n); }
static int sys_pm(void **m, size_t a, size_t n) { return posix_memalign(m, a, n); }
static int g_nostack = 0;
static void load(bool whole, size_t file, size_t largest, int kernels)
{
    void *body = whole ? lsfg_malloc(file) : nullptr;
    void *part = nullptr;
    size_t cap = 0;
    for (int i = 0; i < kernels; i++)
    {
        const size_t n = i == kernels / 2 ? largest : largest / 8 + (size_t)i * 4096;
        if (!whole && n > cap) { lsfg_free(part); part = lsfg_malloc(n); cap = n; }
        void *module = lsfg_malloc(n);           // ps5vk's copy of the SPIR-V
        void *stack = lsfg_malloc(32u << 20);    // the compiler's stack
        g_nostack += !stack;
        void *isa = lsfg_malloc(n * 2);
        lsfg_free(stack);
        lsfg_free(isa);
        lsfg_free(module);
    }
    lsfg_free(part);
    lsfg_free(body);
}
int main(int argc, char **argv)
{
    const bool whole = argc > 1 && atoi(argv[1]);
    const size_t most = argc > 2 ? (size_t)atoi(argv[2]) : 0;
    lsfg_heap_init(sys_malloc, std::free, std::calloc, std::realloc, sys_pm);
    // the start: the arena's 32 MiB and the compiler's first stack fill a chunk
    void *arena = lsfg_malloc(32u << 20);
    lsfg_free(lsfg_malloc(32u << 20));
    const size_t k0 = g_kernel;
    size_t first = 0;
    for (int r = 0; r < 20; r++)
    {
        // Synthetic K Hybrid compile sequence. The FP32 tail is unpacked while
        // the stream buffer is still live, then freed before creating images.
        void *stream = lsfg_malloc(149u << 10);
        void *code = lsfg_malloc(4404u * sizeof(uint32_t));
        if (!stream || !code) return 1;
        load(false, 0, 4404u * sizeof(uint32_t), 1);
        lsfg_free(code);
        lsfg_free(stream);
        load(whole, 6080000, 393464, 16);  // HelixSR
        load(whole, 5200000, 160000, 14);  // FSR4 Lite
        load(whole, 11000000, 300000, 14); // FSR4 Full
        if (!r) first = g_kernel;
    }
    printf("%-6s: kernel memory %zu MiB at the start, %zu after the first round of models, %zu after 20; compiles without a stack %d\n",
           whole ? "whole" : "parts", k0 >> 20, first >> 20, g_kernel >> 20, g_nostack);
    int bad = g_nostack != 0 || g_kernel != first || (most && g_kernel - k0 > most << 20);
    if (most)
    {
        g_limit = g_kernel; // the kernel has nothing left: a large request still gets the stack's block, as before
        void *hold[8]; int got = 0;
        for (auto &h : hold) { h = lsfg_malloc(12u << 20); got += h != nullptr; }
        if (!got) bad = 1, printf("FAIL: the stack's block was refused with no kernel memory left\n");
    }
    (void)arena;
    if (bad) printf("FAIL\n");
    return bad;
}
