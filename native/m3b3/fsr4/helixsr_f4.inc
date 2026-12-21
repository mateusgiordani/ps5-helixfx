// SPDX-License-Identifier: GPL-3.0-only
// Include after Vulkan. Caller owns pipelines, descriptor pools and GPU lifetime.
struct hx_binding {
    uint32_t slot;
    VkDescriptorType type;
    const char *role;
};
struct hx_job {
    const char *name;
    const uint32_t *code;
    uint32_t code_bytes;
    const hx_binding *bindings;
    uint32_t count;
    const uint32_t *args;
    uint32_t arg_bytes, grid[3];
};
#include "helixsr_data.h"

static constexpr unsigned hx_count = sizeof(hx_jobs) / sizeof(hx_jobs[0]);
struct hx_pass {
    VkPipeline pipeline;
    VkPipelineLayout layout;
};
struct hx_slot {
    VkDescriptorSet sets[hx_count];
    uint32_t *mapped[hx_count]; // separate coherent UBO per dispatch
};

// Call only after this slot's previous fence has completed.
static bool hx_update(hx_slot &slot, unsigned index, const uint32_t *args, unsigned bytes)
{
    if (index >= hx_count || !args || !slot.mapped[index] || bytes != hx_jobs[index].arg_bytes)
        return false;
    for (unsigned i = 0; i < bytes / 4; ++i)
        slot.mapped[index][i] = args[i];
    return true;
}

// ps5vk emits a fence per dispatch. Desktop Vulkan needs explicit dependencies.
static bool hx_record(VkCommandBuffer cmd, const hx_pass (&passes)[hx_count], const hx_slot &slot)
{
    for (unsigned i = 0; i < hx_count; ++i)
        if (!passes[i].pipeline || !passes[i].layout || !slot.sets[i])
            return false;
    for (unsigned i = 0; i < hx_count; ++i) {
        const auto &p = passes[i];
        const auto *g = hx_jobs[i].grid;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p.layout, 0, 1,
                                &slot.sets[i], 0, nullptr);
        vkCmdDispatch(cmd, g[0], g[1], g[2]);
#ifdef HELIXSR_DESKTOP
        VkMemoryBarrier b = {};
        b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &b, 0, nullptr, 0, nullptr);
#endif
    }
    return true;
}
