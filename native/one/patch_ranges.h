#pragma once
#include <stdint.h>
#include <string.h>
/* F4z3 (3.4a): the same test over any list of [lo, hi) ranges; each feature checks only its own words */
static inline int ss_words_hit_rng(uint32_t va, const uint8_t *b, uint32_t len, const uint32_t (*rng)[2], int n) {
    for (int k = 0; k < n; k++) {
        const uint64_t lo = rng[k][0], hi = rng[k][1];
        if ((uint64_t)va < hi && (uint64_t)va + len > lo) /* writes into them */
            return 1;
        for (uint32_t i = 0; i + 4u <= len; i++) {
            int32_t rel;
            memcpy(&rel, b + i, 4);
            const uint64_t to = (uint32_t)((int64_t)va + i + 4 + rel);
            if (to + 8u > lo && to < hi)
                return 1;
        }
    }
    return 0;
}
