// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <vulkan/vulkan.h>
#include "packed.h"

#define FSR3_F4S 1
enum { FSR3_P_MV_PREP = 11, FSR3_P_FI_RESOLVE_HW = 15, FSR3_P_FI_RESOLVE_SW = 16,
       FSR3_P_FI_RESOLVE_B10 = 25, FSR3_PASSES = 26 };
struct fsr3_push { uint32_t flags, seq; };
static bool g_fg_hdr, g_fg_hdr_voted, prep32, fail_tag, fail_spec, fail_tag_pipe, fail_retry;
static uint64_t g_fg_uim_pass_rec[64];
static int live, created, destroyed;
static int tagged_compiles, wave64_compiles;
static bool tagged;
static uint32_t mask, bits;
static bool sw_on(const char *) { return prep32; }
static void flog(const char *, const char *, ...) {}

VkResult vkCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo *info,
                              const VkAllocationCallbacks *, VkShaderModule *module)
{
    const bool w32 = info->pCode[2] == 0x4832u;
    if (fail_tag && w32) return VK_ERROR_OUT_OF_HOST_MEMORY;
    // The module made again after a tagged pipeline failed.
    if (fail_retry && !w32 && tagged_compiles) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *module = (VkShaderModule)(uintptr_t)(w32 ? 32 : 64);
    ++live;
    ++created;
    return VK_SUCCESS;
}
void vkDestroyShaderModule(VkDevice, VkShaderModule m, const VkAllocationCallbacks *)
{
    assert(m && live > 0);
    --live;
    ++destroyed;
}
VkResult vkCreateDescriptorSetLayout(VkDevice, const VkDescriptorSetLayoutCreateInfo *,
                                     const VkAllocationCallbacks *, VkDescriptorSetLayout *) { return VK_SUCCESS; }
VkResult vkCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo *,
                                const VkAllocationCallbacks *, VkPipelineLayout *) { return VK_SUCCESS; }
void vkDestroyPipeline(VkDevice, VkPipeline, const VkAllocationCallbacks *) {}
VkResult vkCreateComputePipelines(VkDevice, VkPipelineCache, uint32_t, const VkComputePipelineCreateInfo *ci,
                                  const VkAllocationCallbacks *, VkPipeline *pipe)
{
    assert(live == 1 && ci->stage.module); // one SPIR-V copy while a pipeline compiles
    tagged = (uintptr_t)ci->stage.module == 32;
    ++(tagged ? tagged_compiles : wave64_compiles);
    const auto *spec = ci->stage.pSpecializationInfo;
    if (spec)
    {
        assert(spec->mapEntryCount == 2 && spec->dataSize == 8);
        mask = static_cast<const uint32_t *>(spec->pData)[0];
        bits = static_cast<const uint32_t *>(spec->pData)[1];
        if (fail_spec) return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    else assert(!tagged || prep32);
    if (fail_tag_pipe && tagged) return VK_ERROR_OUT_OF_HOST_MEMORY;
    *pipe = (VkPipeline)(uintptr_t)(spec ? 2 : 1);
    return VK_SUCCESS;
}
#include "production.inc"

static bool build(int pass)
{
    tagged_compiles = wave64_compiles = 0;
    g_fsr3_pipe[pass] = VK_NULL_HANDLE;
    const bool ok = fsr3_pass(nullptr, pass, nullptr, 0);
    assert(!live && created == destroyed);
    return ok;
}

int main()
{
    g_fg_uim_pass_rec[7] = 8;
    for (int pass : {15, 16})
        for (bool hdr : {false, true})
            for (bool voted : {false, true})
            {
                g_fg_hdr = hdr;
                g_fg_hdr_voted = voted;
                assert(fsr3_pass(nullptr, pass, nullptr, 0) && !live);
                const unsigned expected = FSR3_SPEC_ON | 512u | 16384u |
                    (pass == 16 ? 129u : 0u);
                assert(tagged == (pass == 16) && mask == ~0u && bits == expected);
                const auto general = g_fsr3_pipe[pass];
                g_fg_hdr = !hdr;
                assert(fsr3_pipe_for(pass, {expected, 8}) != general);
                for (unsigned i = 0; i < 32; ++i)
                    assert(fsr3_pipe_for(pass, {expected ^ (1u << i), 8}) == general);
                assert(fsr3_pipe_for(pass, {expected, 7}) == general);
                g_fsr3_nospec = true;
                assert(fsr3_pipe_for(pass, {expected, 8}) == general);
                g_fsr3_nospec = false;
            }
    // FSR3 built on an HDR display, which then goes to SDR: pass 15 still matches.
    constexpr uint32_t sdr = FSR3_SPEC_ON | 512u | 16384u, sw = sdr | 129u;
    g_fg_hdr = g_fg_hdr_voted = true;
    assert(build(15) && build(16));
    assert(fsr3_pipe_for(16, {sw, 8}) == g_fsr3_spec[1] && g_fsr3_spec[1]);
    g_fg_hdr = false;
    assert(fsr3_pipe_for(15, {sdr, 8}) == g_fsr3_spec[0] && g_fsr3_spec[0]);
    // UI motion off (bit 14 clear) resolves on the general pipelines.
    assert(fsr3_pipe_for(15, {sdr & ~16384u, 8}) == g_fsr3_pipe[15]);
    assert(fsr3_pipe_for(16, {sw & ~16384u, 8}) == g_fsr3_pipe[16]);

    // Pass 16: no tagged module, then a tagged module whose pipeline fails. Both take exact Wave64.
    fail_tag = true;
    assert(build(16) && !tagged && tagged_compiles == 0 && wave64_compiles == 2);
    assert(mask == ~0u && fsr3_pipe_for(16, {sw, 8}) == g_fsr3_spec[1] && g_fsr3_spec[1]);
    fail_tag = false;
    fail_tag_pipe = true;
    assert(build(16) && !tagged && tagged_compiles == 1 && wave64_compiles == 2);
    assert(mask == ~0u && bits == sw && fsr3_pipe_for(16, {sw, 8}) == g_fsr3_spec[1] && g_fsr3_spec[1]);
    // The Wave64 module cannot be made again: general.
    fail_retry = true;
    assert(build(16) && tagged_compiles == 1 && wave64_compiles == 1 && !g_fsr3_spec[1]);
    assert(fsr3_pipe_for(16, {sw, 8}) == g_fsr3_pipe[16] && g_fsr3_pipe[16]);
    fail_retry = fail_tag_pipe = false;
    // Both exact pipelines fail: general.
    fail_spec = true;
    assert(build(16) && tagged_compiles == 1 && wave64_compiles == 2 && !g_fsr3_spec[1]);
    assert(fsr3_pipe_for(16, {sw, 8}) == g_fsr3_pipe[16] && g_fsr3_pipe[16]);
    fail_spec = false;

    for (bool enable : {false, true})
    {
        prep32 = enable;
        for (int pass : {11, 17, 21, 24})
        {
            assert(build(pass) && g_fsr3_pipe[pass]);
            assert(tagged == (enable && pass == 11));
        }
    }
    // prep32 on: a failed tagged module or pipeline falls back to Wave64 and pass 11 is still built.
    fail_tag = true;
    assert(build(11) && g_fsr3_pipe[11] && !tagged && tagged_compiles == 0 && wave64_compiles == 1);
    fail_tag = false;
    fail_tag_pipe = true;
    assert(build(11) && g_fsr3_pipe[11] && !tagged && tagged_compiles == 1 && wave64_compiles == 1);
    fail_retry = true;
    assert(!build(11) && !g_fsr3_pipe[11]);
    fail_retry = fail_tag_pipe = false;
    assert(created == destroyed);
    printf("FSR3 resolve PASS, %d modules created and destroyed\n", created);
}
