// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <cstdint>
#include <algorithm>
// Only the fields consumed by the helper are needed for the host stub.
using VkDevice = int;
using VkShaderModule = int;
using VkAllocationCallbacks = void;
enum VkResult { VK_SUCCESS, VK_ERROR_OUT_OF_HOST_MEMORY };
constexpr int VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO = 16;
struct VkShaderModuleCreateInfo { int sType; size_t codeSize; const uint32_t *pCode; };
#define g_mvfg_spv_words mv_words
#define g_fsr3_spv_words fs_words
#include MV_HEADER
#include FS_HEADER
#undef g_mvfg_spv_words
#undef g_fsr3_spv_words

static const uint32_t *expected;
static unsigned bytes, calls, live, peak, total, packed;
static bool fail_alloc, fail_vk;
static void *allocate(size_t n)
{
    assert(!live && n == bytes && n <= 512 * 1024);
    if (fail_alloc) return nullptr;
    ++live;
    return std::malloc(n);
}
static void release(void *p)
{
    assert(live == 1 && p);
    --live;
    std::free(p);
}
static VkResult create(VkDevice, const VkShaderModuleCreateInfo *info,
                       const VkAllocationCallbacks *, VkShaderModule *)
{
    ++calls;
    assert(live && info->codeSize == bytes && !memcmp(info->pCode, expected, bytes));
    return fail_vk ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}
#include <stdlib.h>
#define malloc allocate
#define free release
#define vkCreateShaderModule create
#include MV_PACKED
#include FS_PACKED
#include "fsr4/hxk_easu_spv.h"
#include "easu_raw.h"
#include "fsr4/hxk_spatial_spv.h"
#include "spatial_raw.h"
#undef vkCreateShaderModule
#undef malloc
#undef free

template<size_t N>
static void check(const uint32_t *const (&raw)[N], const uint32_t (&words)[N], const spv_blob (&blobs)[N])
{
    for (unsigned i = 0; i < N; ++i) {
        expected = raw[i];
        bytes = words[i] * 4;
        peak = std::max(peak, bytes);
        total += bytes;
        auto blob = blobs[i];
        packed += blob.bytes;
        auto run = [&](spv_blob input, bool pass, unsigned invoked) {
            calls = 0;
            VkShaderModule module{};
            assert(spv_create_module({}, input, words[i], &module) == pass);
            assert(!live && calls == invoked);
        };
        run(blob, true, 1);
        fail_alloc = true;
        run(blob, false, 0);
        fail_alloc = false;
        fail_vk = true;
        run(blob, false, 1);
        fail_vk = false;
        run({blob.data, blob.bytes - 1, blob.crc}, false, 0);
        run({blob.data, blob.bytes, blob.crc ^ 1}, false, 0);
        std::vector<uint8_t> bad(blob.data, blob.data + blob.bytes);
        bad[bad.size()/2] ^= 1;
        run({bad.data(), blob.bytes, blob.crc}, false, 0);
        assert(!spv_create_module({}, blob, 131073, nullptr));
    }
}
int main()
{
    static_assert(sizeof(mv_words) == 14 * 4 && sizeof(fs_words) == 26 * 4);
    check(g_mvfg_spv, mv_words, g_mvfg_spv_packed);
    check(g_fsr3_spv, fs_words, g_fsr3_spv_packed);
    const uint32_t *const easu[] = {easu_raw};
    assert(sizeof(easu_raw) == g_hxk_easu_spv_words[0] * 4);
    check(easu, g_hxk_easu_spv_words, g_hxk_easu_spv_packed);
    const uint32_t *const spatial[] = {lanczos2_ar_raw, catmull_rom_raw, jinc2_ar_raw};
    assert(sizeof lanczos2_ar_raw == g_hxk_spatial_spv_words[0] * 4 && sizeof catmull_rom_raw == g_hxk_spatial_spv_words[1] * 4 &&
           sizeof jinc2_ar_raw == g_hxk_spatial_spv_words[2] * 4);
    check(spatial, g_hxk_spatial_spv_words, g_hxk_spatial_spv_packed);
    printf("%s + %s + hxk_easu + hxk_spatial PASS 14+26+1+3 modules, %u -> %u bytes, peak %u\n", MV_HEADER, FS_HEADER, total, packed, peak);
}
