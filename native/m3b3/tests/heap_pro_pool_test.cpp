/* heap_pro_pool_test.cpp - host tests for native/m3b3/heap_pool.h (v1.3) */
#include "../heap_pool.h"
#include <cstdio>

static int g_fails = 0;
#define CHECK(cond, ...)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(cond))                                                                                                   \
        {                                                                                                              \
            fprintf(stderr, "FAIL line %d: ", __LINE__);                                                               \
            fprintf(stderr, __VA_ARGS__);                                                                              \
            fprintf(stderr, "\n");                                                                                     \
            g_fails++;                                                                                                 \
        }                                                                                                              \
    } while (0)

int main(void)
{
    CHECK(m3_heap_pool_slice(0ull) == 0ull, "base PS5 (0) must get 0 slice");
    CHECK(m3_heap_pool_slice(512ull << 20) == 0ull, "512 MiB pool must get 0 slice");
    CHECK(m3_heap_pool_slice((768ull << 20) - 1ull) == 0ull, "768 MiB - 1 must get 0 slice");
    CHECK(m3_heap_pool_slice(768ull << 20) == HEAP_PRO_SLICE, "768 MiB pool must get 224 MiB slice");
    CHECK(m3_heap_pool_slice(978ull << 20) == HEAP_PRO_SLICE, "978 MiB Pro pool must get 224 MiB slice");
    CHECK((978ull << 20) - m3_heap_pool_slice(978ull << 20) == (754ull << 20), "Pro driver remainder should be 754 MiB");

    if (g_fails == 0)
        printf("heap_pro_pool_test: ALL PASS\n");
    return g_fails ? 1 : 0;
}
