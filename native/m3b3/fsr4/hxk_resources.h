// SPDX-License-Identifier: GPL-3.0-only
// Device-local K resources. No external views, descriptors or CPU frame slots
// are owned here. The caller supplies the budget remaining after those costs.
#pragma once
#include <vulkan/vulkan.h>
#include "hxk_bundle.h"

namespace hxk {
// Hybrid's 4K finish: K's 1440p output for EASU, and the network's input and residual for LS1.
enum class Finish { none, easu, ls1 };
struct Resources {
    VkDevice dev{};
    VkBuffer buffers[3]{}; // arena, exposure sums, reduction
    VkImage images[10]{};  // roles 80..86, then the finish: 1440p output, LS1 input, LS1 residual
    VkImageView views[10]{};
    VkDeviceMemory memory[13]{};
    VkDeviceSize charged{}, expo{}; // expo: bytes of each exposure buffer
    Resources() = default;
    Resources(const Resources&) = delete;
    Resources& operator=(const Resources&) = delete;

    // Call only after all consumers have retired or before first submission.
    void release() {
        if(!dev) return;
        for(auto& v:views) if(v) { vkDestroyImageView(dev,v,nullptr); v={}; }
        for(auto& i:images) if(i) { vkDestroyImage(dev,i,nullptr); i={}; }
        for(auto& b:buffers) if(b) { vkDestroyBuffer(dev,b,nullptr); b={}; }
        for(auto& m:memory) if(m) { vkFreeMemory(dev,m,nullptr); m={}; }
        dev={}; charged=0;
    }

    bool allocate(VkPhysicalDevice gpu,VkDevice device,const HxkHeader& h,
                  VkDeviceSize remaining,bool tiles=false,bool rg16=false,Finish finish=Finish::none) {
        const HxkLayout& l=h.layout;
        if(dev || !gpu || !device || l.ow!=2560 || l.oh!=1440 || l.w84!=5120 ||
           l.h84!=2880 || l.w86!=640 || l.h86!=384 || l.win[3]!=80946432) return false;
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu,&props);
        if(props.limits.maxImageDimension2D<l.w84 || props.limits.maxPushConstantsSize<96 ||
           props.limits.maxStorageBufferRange<l.win[3]) return false;
        VkPhysicalDeviceMemoryProperties types{};
        vkGetPhysicalDeviceMemoryProperties(gpu,&types);
        dev=device; expo=hxk_expo_bytes(&h);
        auto fail=[&]() { release(); return false; };
        const unsigned total=finish==Finish::ls1 ? 13 : finish==Finish::easu ? 11 : 10;
        VkMemoryAllocateInfo alloc[13]{};
        VkFormat format[10]{};
        for(unsigned j=0;j<total;j++) {
            VkMemoryRequirements req{};
            if(j<3) {
                VkBufferCreateInfo b{};
                b.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
                b.size=j?expo:l.win[3];
                b.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT;
                if(vkCreateBuffer(dev,&b,nullptr,&buffers[j])!=VK_SUCCESS) return fail();
                vkGetBufferMemoryRequirements(dev,buffers[j],&req);
            } else {
                const unsigned i=j-3;
                VkImageCreateInfo a{};
                a.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
                a.imageType=VK_IMAGE_TYPE_2D;
                a.format=format[i]=i<2 ? VK_FORMAT_R16G16_SFLOAT :
                    i==4 || i==5 ? (rg16 ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16_SFLOAT) :
                    i==8 ? VK_FORMAT_R8G8B8A8_UNORM : i==9 ? VK_FORMAT_R16_SFLOAT :
                                                            VK_FORMAT_R16G16B16A16_SFLOAT;
                a.extent=i<2 ? VkExtent3D{1,1,1} : i<4 ? VkExtent3D{l.ow,l.oh,1} :
                         i<6 || i==9 ? VkExtent3D{l.w84,l.h84,1} : i==6 ? VkExtent3D{l.w86,l.h86,1} :
                         VkExtent3D{l.ow,l.oh,1};
                a.samples=VK_SAMPLE_COUNT_1_BIT;
                a.mipLevels=a.arrayLayers=1;
                a.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
                if(tiles && i>=2 && i<7) a.usage|=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
                if(vkCreateImage(dev,&a,nullptr,&images[i])!=VK_SUCCESS) return fail();
                vkGetImageMemoryRequirements(dev,images[i],&req);
            }
            if(!req.size || !req.alignment || req.size>remaining-charged) return fail();
            auto& m=alloc[j];
            m.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            m.allocationSize=req.size;
            charged+=req.size;
            unsigned t=0;
            for(;t<types.memoryTypeCount;t++)
                if((req.memoryTypeBits&(1u<<t)) &&
                   (types.memoryTypes[t].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
            if(t==types.memoryTypeCount) return fail();
            m.memoryTypeIndex=t;
        }
        // Separate allocations at offset zero meet each resource's alignment.
        for(unsigned j=0;j<total;j++) {
            if(vkAllocateMemory(dev,&alloc[j],nullptr,&memory[j])!=VK_SUCCESS) return fail();
            if(j<3) {
                if(vkBindBufferMemory(dev,buffers[j],memory[j],0)!=VK_SUCCESS) return fail();
            } else {
                unsigned i=j-3;
                if(vkBindImageMemory(dev,images[i],memory[j],0)!=VK_SUCCESS) return fail();
                VkImageViewCreateInfo v{};
                v.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
                v.image=images[i]; v.format=format[i]; v.viewType=VK_IMAGE_VIEW_TYPE_2D;
                v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
                if(vkCreateImageView(dev,&v,nullptr,&views[i])!=VK_SUCCESS) return fail();
            }
        }
        return true;
    }
};
} // namespace hxk
