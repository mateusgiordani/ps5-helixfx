// SPDX-License-Identifier: GPL-3.0-only
// ls1_byof.h's interface for hx_fast_test.cpp: a pack that is good or bad as the test says (the real reader has its own
// test, ls1_byof_test.cpp). No shader of LS1 is here: load() returns five header words.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static bool g_ls1_good = true, g_ls1_loads = true;
namespace ls1
{
static constexpr uint32_t SHARPNESS = 5;
struct Pack
{
    const char *verify(const char *) { return g_ls1_good ? nullptr : "damaged"; }
    uint32_t *load(uint32_t sharpness, uint32_t *words)
    {
        if (!g_ls1_loads || sharpness >= SHARPNESS)
            return nullptr;
        uint32_t *const w = static_cast<uint32_t *>(calloc(5, 4));
        w[0] = 0x07230203u, w[4] = sharpness;
        *words = 5;
        return w;
    }
};
}
