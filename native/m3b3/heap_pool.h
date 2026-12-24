/* heap_pool.h - issue #12 (21 Dec, PS5 Pro 13.60, ViceFX 1.0.0/1.1.0): the module heap's memory on a console with the
 * driver's device-memory pool (a Pro; m3b3c.c gives a base PS5 none).
 *
 * When the pool is a Pro's (978 MiB handed to the module), the pool's last HEAP_PRO_SLICE bytes become the heap's
 * first chunk before lsfg_heap_probe, so the probe takes nothing from the kernel. Base PS5 has no pool (returns 0). */
#pragma once
#include <stdint.h>

#define HEAP_PRO_SLICE (224ull << 20)
#define HEAP_PRO_MIN_POOL (768ull << 20) /* a Pro's pool is 978 MiB here; m3b3c.c gives a base PS5 none */

/* the bytes of the pool the heap gets first (0: none - no pool, or one too small to spare them) */
static inline uint64_t m3_heap_pool_slice(uint64_t pool_bytes)
{
    return pool_bytes >= HEAP_PRO_MIN_POOL ? HEAP_PRO_SLICE : 0;
}
