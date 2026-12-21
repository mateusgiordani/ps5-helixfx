// SPDX-License-Identifier: GPL-3.0-only
// Include after helixsr_k_byof.inc. Queue ownership and external image
// transitions are the caller's responsibility. One complete descriptor set
// per stage per in-flight ring slot. Stage indices are HXPS5K01 order.
#pragma once
#include <vulkan/vulkan.h>
namespace hxk {
struct Stage { VkPipeline pipeline; VkPipelineLayout layout; VkDescriptorSet set; };
struct Slots {
    Stage stage[33];
    VkBuffer arena,sums,reduced;
    VkImage currentExposure;
};
// Role written by each producer and consumed in the next dispatch. The
// recursive blocks repeatedly update the same temporary (3,10,12).
static constexpr uint8_t nextRole[27]={
    7,5,7,5, 3,3,3,3,3,3,7, 10,10,10,10,10,8,
    12,12,12,12,12,5, 7,5,7,5
};
inline void bufferSync(VkCommandBuffer cb,VkBuffer b,VkDeviceSize offset,VkDeviceSize n) {
    VkBufferMemoryBarrier d{};
    d.sType=VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    d.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
    d.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
    d.srcQueueFamilyIndex=d.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    d.buffer=b; d.offset=offset; d.size=n;
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0,0,nullptr,1,&d,0,nullptr);
}
inline void record(const Model& model,const Frame& frame,const Slots& slots,VkCommandBuffer cb,bool narrow) {
    constexpr auto cs=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    const auto& l=model.h.layout;
    auto run=[&](unsigned index,unsigned x,unsigned y,const Push* p=nullptr) {
        const auto& s=slots.stage[index];
        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,s.pipeline);
        vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,s.layout,0,1,&s.set,0,nullptr);
        if(p) vkCmdPushConstants(cb,s.layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push),p);
        vkCmdDispatch(cb,x,y,1);
        if(!narrow) {
            VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,VK_ACCESS_MEMORY_WRITE_BIT,
                              VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
            vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                                 0,1,&b,0,nullptr,0,nullptr);
        }
    };
    if(frame.expose) {
        run(0,l.expo,1);
        if(narrow) bufferSync(cb,slots.sums,0,VK_WHOLE_SIZE);
        run(1,1,1);
        if(narrow) bufferSync(cb,slots.reduced,0,VK_WHOLE_SIZE);
        run(2,1,1);
        if(narrow) {
            VkImageMemoryBarrier b{};
            b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT; b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
            b.oldLayout=b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
            b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            b.image=slots.currentExposure;
            b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            vkCmdPipelineBarrier(cb,cs,cs,0,0,nullptr,0,nullptr,1,&b);
        }
    }
    run(3,l.in_x,l.in_y);
    auto sync=[&](unsigned r) {bufferSync(cb,slots.arena,l.role[r].offset,l.role[r].size);};
    if(narrow) sync(5);
    for(unsigned s=0;s<28;s++) {
        auto g=l.grid[frame.phase][s];
        run(s+5,g[0],g[1],&model.push[s]);
        if(narrow && s<27) {
            sync(nextRole[s]);
            // Skip tensors and other non-adjacent readers.
            if(s==0) sync(8);
            if(s==9) sync(7);
        }
    }
    // Previous exposure read by output, then overwritten by keep (WAR).
    if(narrow) vkCmdPipelineBarrier(cb,cs,cs,0,0,nullptr,0,nullptr,0,nullptr);
    run(4,1,1);
    // Caller makes output and next-frame state visible after this block.
}
} // namespace hxk
