/* fx_class_test.cpp - host tests for native/m3b3/fx_class.h (v1.3) */
#include "../fx_class.h"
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
    volatile uint64_t ring[FXC_RING] = {};
    uint8_t r = 0;

    /* Game TAA (empty ring): always OK */
    CHECK(fx_cls_ok(ring, 10, false, &r) && r == 0, "empty ring should allow FG");

    /* Sequence: PLAIN x5 -> FXCHG + MID x5 -> HELD x1 -> MID x3 -> PLAIN x3 */
    uint64_t f = 10;
    for (int i = 0; i < 5; i++, f++)
        ring[f & FXC_MASK] = fx_cls_pack(f, FXC_PLAIN, false, false);
    CHECK(fx_cls_ok(ring, 14, false, &r), "steady PLAIN must allow FG");

    /* Frame 15: effect onset (FXCHG + MID) */
    ring[15 & FXC_MASK] = fx_cls_pack(15, FXC_MID, false, true);
    CHECK(!fx_cls_ok(ring, 15, false, &r) && r == 5, "FXCHG frame must skip (reason=5, got %u)", r);

    /* Frame 16: steady MID right after FXCHG (FXCHG +-1 guard) */
    ring[16 & FXC_MASK] = fx_cls_pack(16, FXC_MID, false, false);
    CHECK(!fx_cls_ok(ring, 16, false, &r) && r == 5, "frame after FXCHG must skip (reason=5, got %u)", r);

    /* Frame 17..19: steady MID (Focus L3+R3 active) -> FG runs smoothly! */
    ring[17 & FXC_MASK] = fx_cls_pack(17, FXC_MID, false, false);
    CHECK(fx_cls_ok(ring, 17, false, &r), "steady MID must allow FG by default");
    CHECK(!fx_cls_ok(ring, 17, true, &r) && r == 6, "safe_mid must skip MID (reason=6, got %u)", r);

    /* Frame 18: transient HELD (damage filter odd shape) */
    ring[18 & FXC_MASK] = fx_cls_pack(18, FXC_HELD, false, false);
    CHECK(!fx_cls_ok(ring, 18, false, &r) && r == 1, "HELD must skip (reason=1, got %u)", r);

    /* Frame 19: back to MID right after HELD -> prev was HELD, skip! */
    ring[19 & FXC_MASK] = fx_cls_pack(19, FXC_MID, false, false);
    CHECK(!fx_cls_ok(ring, 19, false, &r) && r == 1, "frame after HELD must skip (reason=1, got %u)", r);

    /* Frame 20: steady MID resumed -> FG resumes immediately with zero restart! */
    ring[20 & FXC_MASK] = fx_cls_pack(20, FXC_MID, false, false);
    CHECK(fx_cls_ok(ring, 20, false, &r), "steady MID after recovery must allow FG");

    /* Frame 21: RESET on PLAIN -> skip */
    ring[21 & FXC_MASK] = fx_cls_pack(21, FXC_MID, true, false);
    CHECK(!fx_cls_ok(ring, 21, false, &r) && r == 4, "RESET must skip (reason=4, got %u)", r);

    /* Frame 22: class transition MID -> PLAIN without FXCHG -> skip */
    ring[22 & FXC_MASK] = fx_cls_pack(22, FXC_PLAIN, false, false);
    CHECK(!fx_cls_ok(ring, 22, false, &r) && r == 3, "MID->PLAIN transition must skip (reason=3, got %u)", r);

    /* Frame 23: steady PLAIN -> OK */
    ring[23 & FXC_MASK] = fx_cls_pack(23, FXC_PLAIN, false, false);
    CHECK(fx_cls_ok(ring, 23, false, &r), "steady PLAIN after transition must allow FG");

    /* Frame 24: NOBLOCK -> skip */
    ring[24 & FXC_MASK] = fx_cls_pack(24, FXC_NOBLOCK, false, false);
    CHECK(!fx_cls_ok(ring, 24, false, &r) && r == 2, "NOBLOCK must skip (reason=2, got %u)", r);

    if (g_fails == 0)
        printf("fx_class_test: ALL PASS\n");
    return g_fails ? 1 : 0;
}
