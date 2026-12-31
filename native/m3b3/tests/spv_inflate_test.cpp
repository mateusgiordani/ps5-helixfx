// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <type_traits>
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
        auto run = [&](spv_blob input, bool pass, unsigned invoked, spv_wave_policy policy = spv_wave_policy::SPV_WAVE_PRESERVE) {
            calls = 0;
            VkShaderModule module{};
            assert(spv_create_module({}, input, words[i], &module, policy) == pass);
            assert(!live && calls == invoked);
        };
        run(blob, true, 1);
        std::vector<uint32_t> changed(raw[i], raw[i] + words[i]);
        expected = changed.data();
        changed[2] = 0x4832u;
        run(blob, true, 1, spv_wave_policy::SPV_WAVE_FORCE32);
        changed[2] = raw[i][2] == 0x4832u ? 0 : raw[i][2];
        run(blob, true, 1, spv_wave_policy::SPV_WAVE_FORCE64);
        expected = raw[i];
        run({blob.data, blob.bytes, blob.crc ^ 1}, false, 0, spv_wave_policy::SPV_WAVE_FORCE32);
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
static void tagged_header()
{
    using policy = spv_wave_policy;
    static_assert(!std::is_convertible_v<bool, policy>);
    // A single uncompressed DEFLATE block containing a five-word SPIR-V header.
    uint8_t block[25] = {1, 20, 0, 235, 255};
    uint32_t header[] = {0x07230203, 0x10000, 0x4832, 1, 0};
    memcpy(block + 5, header, sizeof header);
    spv_blob blob{block, sizeof block, 0x86a67876u};
    expected = header;
    bytes = sizeof header;
    calls = 0;
    VkShaderModule module{};
    assert(spv_create_module({}, blob, 5, &module, policy::SPV_WAVE_PRESERVE));
    header[2] = 0;
    assert(spv_create_module({}, blob, 5, &module, policy::SPV_WAVE_FORCE64));
    assert(!spv_create_module({}, blob, 4, &module, policy::SPV_WAVE_FORCE32));
    block[5] ^= 1;
    blob.crc = 0xe3c14330u;
    assert(!spv_create_module({}, blob, 5, &module, policy::SPV_WAVE_FORCE32));
    assert(calls == 2 && !live);
}

int main()
{
    tagged_header();
    static_assert(sizeof(mv_words) == (MVFG_SPV_RW == 1920 ? 16 : 15) * 4 && sizeof(fs_words) == 26 * 4);
    for (unsigned i = 0; i < sizeof(mv_words) / sizeof(*mv_words); ++i) {
        const bool mixed = MVFG_SPV_RW == 1920 && MVFG_SPV_RH == 1080 && (i == 4 || i == 12);
        assert((g_mvfg_spv[i][2] == 0x4832u) == mixed);
        std::vector<uint32_t> stock(g_mvfg_spv[i], g_mvfg_spv[i] + mv_words[i]);
        if (mixed) stock[2] = 0;
        expected = stock.data();
        bytes = mv_words[i] * 4;
        VkShaderModule module{};
        assert(spv_create_module({}, g_mvfg_spv_packed[i], mv_words[i], &module, spv_wave_policy::SPV_WAVE_FORCE64));
        assert(!live);
    }
    check(g_mvfg_spv, mv_words, g_mvfg_spv_packed);
    check(g_fsr3_spv, fs_words, g_fsr3_spv_packed);
    const uint32_t *const easu[] = {easu_raw};
    assert(sizeof(easu_raw) == g_hxk_easu_spv_words[0] * 4);
    check(easu, g_hxk_easu_spv_words, g_hxk_easu_spv_packed);
    const uint32_t *const spatial[] = {lanczos2_ar_raw, catmull_rom_raw, jinc2_ar_raw, cr_sharp_raw};
    assert(sizeof lanczos2_ar_raw == g_hxk_spatial_spv_words[0] * 4 && sizeof catmull_rom_raw == g_hxk_spatial_spv_words[1] * 4 &&
           sizeof jinc2_ar_raw == g_hxk_spatial_spv_words[2] * 4 && sizeof cr_sharp_raw == g_hxk_spatial_spv_words[3] * 4);
    check(spatial, g_hxk_spatial_spv_words, g_hxk_spatial_spv_packed);
    printf("%s + %s + hxk_easu + hxk_spatial PASS %zu+26+1+4 modules, %u -> %u bytes, peak %u\n", MV_HEADER, FS_HEADER, sizeof(mv_words) / sizeof(*mv_words), total, packed, peak);
}
