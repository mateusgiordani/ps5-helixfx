// SPDX-License-Identifier: GPL-3.0-only
// The runner extracts the production placement functions into the temporary include.
#include "../f4t_pick.h"
#include "../f5_pick.h"
#include <cassert>
#include <cstdio>
constexpr uint64_t M = 1ull << 20;
constexpr unsigned LSFG_W = 3840, LSFG_H = 2160;
constexpr int VK_NULL_HANDLE = 0, VK_SUCCESS = 0, VMA_MEMORY_USAGE_CPU_TO_GPU = 1,
              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT = 2;
struct VmaAllocationCreateInfo { int usage, requiredFlags; };
struct VmaPoolCreateInfo { uint32_t memoryTypeIndex, minBlockCount, maxBlockCount; uint64_t blockSize; };
struct { int va; } g_f4;
struct {
    float flow;
    uint32_t type, made_img, made_buf, refused, blocks0;
    uint64_t made_bytes, largest, unused0, kfree0;
} g_f4t;
static int g_f4t_pool;
static uint64_t available, largest, live, concurrent;
static bool g_fg_nomotion = true, fail;
static void f4fg_free(uint64_t *big, uint64_t *sum) { *big = largest; *sum = available; }
static void f4s_kernel_blocks(uint64_t *sum, uint32_t *blocks) { *sum = available; *blocks = live ? 2 : 1; }
static uint64_t f4s_pool_free(int p) { assert(p == 7); return live - g_f4t.made_bytes; }
static double f4s_mib(uint64_t v) { return double(v)/M; }
static void f4s_log(const char *, ...) {}
static int vmaFindMemoryTypeIndex(int, unsigned, VmaAllocationCreateInfo *a, uint32_t *t)
{
    assert(a->requiredFlags == VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    *t = 0;
    return VK_SUCCESS;
}
static int vmaCreatePool(int, VmaPoolCreateInfo *p, int *pool)
{
    assert(!live && p->minBlockCount == 1 && p->maxBlockCount == 1);
    if (fail) return -1;
    *pool = 7;
    live = p->blockSize;
    available -= live + concurrent;
    return VK_SUCCESS;
}
static void vmaDestroyPool(int, int p)
{
    assert(p == 7 && live);
    available += live;
    live = 0;
}
#include "placement.inc"
int main()
{
    g_f4t.flow = .5f;
    largest = 40*M;
    available = 152*M - 1;
    assert(!f4t_place_before() && !live);
    ++available;
    fail = true;
    assert(!f4t_place_before() && !live);
    fail = false;
    concurrent = 1;
    assert(!f4t_place_before() && !live && !g_f4t_pool);
    concurrent = 0;
    available = 230*M;
    for (int i = 0; i < 100; ++i) {
        g_f4t.flow = i % 2 ? .375f : .5f;
        g_f4t.made_bytes = 0;
        assert(f4t_place_before() && live == (i % 2 ? 26 : 40)*M);
        assert(!f4t_place_before());
        g_f4t.made_img = 151;
        g_f4t.made_buf = 16;
        g_f4t.made_bytes = i % 2 ? 21588992 : 37146880;
        assert(f4t_place_after(true) && !f4t_leak(g_f4t.kfree0, available));
        ++g_f4t.refused;
        assert(!f4t_place_after(false));
        f4t_destroy_pool();
        f4t_destroy_pool();
        assert(!live && !g_f4t_pool && available == 230*M);
    }
    for (unsigned profile=0; profile<3; ++profile) {
        const uint64_t bytes = f5_lsfg4_pool(profile);
        largest = bytes-1;
        assert(!f4t_place_before(bytes));
        largest = bytes;
        assert(f4t_place_before(bytes) && live == bytes);
        g_f4t.made_img = profile == 2 ? 253 : 228;
        g_f4t.made_buf = 1;
        g_f4t.made_bytes = bytes-M;
        assert(f4t_place_after(true));
        f4t_destroy_pool();
        assert(!live && available == 230*M);
    }
    puts("F4t pool PASS: admission, allocation failure, rollback, 100 release cycles");
}
