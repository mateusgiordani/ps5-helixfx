// SPDX-License-Identifier: GPL-3.0-or-later
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <cassert>
#include <cstdio>
#include <map>
#include <set>
#include <vector>
#include "../lsfg_byof.inc"
#include "../f5_pick.h"
#include "../f4t_pick.h"

constexpr unsigned F4_RING = 8;
using VmaAllocator = int;
using VmaAllocation = int;
using VmaPool = int;
enum { VMA_ALLOCATION_CREATE_MAPPED_BIT=1, VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT=2 };
struct VmaAllocationCreateInfo { int pool, flags; };
struct VmaAllocationInfo {
    void *pMappedData;
    VkDeviceSize size, offset;
    unsigned memoryType;
    VkDeviceMemory deviceMemory;
};
static size_t serial=10, capacity, checks, stop, modules, dispatches, updates;
static void *mapping;
static std::set<void *> live;
static std::map<VkImage,size_t> sizes, offsets;
static std::vector<VkDescriptorSet> sets;
static std::vector<VkPipeline> pipes;
static VkPipeline bound;
static VkDescriptorSet selected;
static VkDeviceSize ubo;
template<class T> static VkResult make(T *p) {
    *p = reinterpret_cast<T>(++serial);
    assert(live.insert(*p).second);
    return VK_SUCCESS;
}
static void drop(void *p) { assert(live.erase(p)==1); }
#define MOCK(Name) \
static VkResult vkCreate##Name(VkDevice,const Vk##Name##CreateInfo *,void *,Vk##Name *p){return make(p);} \
static void vkDestroy##Name(VkDevice,Vk##Name p,void *){drop(p);}
MOCK(ImageView)
MOCK(Sampler)
MOCK(PipelineLayout)
MOCK(DescriptorPool)
#undef MOCK
// Pool destruction implicitly releases all its sets.
static void releasePool(VkDevice d,VkDescriptorPool p,void *a) {
    for (auto s:sets) drop(s);
    sets.clear();
    vkDestroyDescriptorPool(d,p,a);
}
#define vkDestroyDescriptorPool releasePool
static VkResult vkCreateDescriptorSetLayout(VkDevice,const VkDescriptorSetLayoutCreateInfo *ci,void *,VkDescriptorSetLayout *p) {
    assert(ci->bindingCount && ci->bindingCount<=17);
    for (unsigned i=0;i<ci->bindingCount;i++) assert(ci->pBindings[i].binding==ci->pBindings[0].binding+i);
    return make(p);
}
static void vkDestroyDescriptorSetLayout(VkDevice,VkDescriptorSetLayout p,void *) {drop(p);}
static VkResult vkAllocateDescriptorSets(VkDevice,const VkDescriptorSetAllocateInfo *,VkDescriptorSet *p) {
    make(p); sets.push_back(*p); return VK_SUCCESS;
}
static void vkUpdateDescriptorSets(VkDevice,unsigned n,const VkWriteDescriptorSet *w,unsigned,void *) {
    for (unsigned i=0;i<n;++i) {
        assert(live.count(w[i].dstSet));
        if (w[i].pBufferInfo) {
            assert(w[i].dstBinding==0 && w[i].pBufferInfo->range==32);
            ubo=w[i].pBufferInfo->offset;
        } else assert(w[i].pImageInfo && w[i].pImageInfo->imageView);
        ++updates;
    }
}
static VkResult vmaCreateBuffer(int,const VkBufferCreateInfo *b,const VmaAllocationCreateInfo *a,
                                VkBuffer *p,int *alloc,VmaAllocationInfo *info) {
    assert(a->pool==1 && a->flags==3 && !mapping && b->size<=capacity);
    mapping=malloc(b->size);
    memset(mapping,0xcd,b->size);
    *info={mapping,b->size,512,0,(VkDeviceMemory)1};
    *alloc=1;
    return make(p);
}
static void vmaDestroyBuffer(int,VkBuffer p,int) {
    assert(sizes.empty()); drop(p); free(mapping); mapping=nullptr;
}
static VkResult vkCreateImage(VkDevice,const VkImageCreateInfo *c,void *,VkImage *p) {
    assert(c->tiling==VK_IMAGE_TILING_OPTIMAL && !c->flags);
    make(p);
    sizes[*p]=((c->extent.width*(c->format==VK_FORMAT_R16_SFLOAT?2:4)+255)&~255u)*c->extent.height;
    return VK_SUCCESS;
}
static void vkDestroyImage(VkDevice,VkImage p,void *) { assert(sizes.erase(p)); offsets.erase(p); drop(p); }
static void vkGetImageMemoryRequirements(VkDevice,VkImage p,VkMemoryRequirements *r) { *r={sizes.at(p),256,1}; }
static VkResult vkBindImageMemory(VkDevice,VkImage p,VkDeviceMemory m,VkDeviceSize off) {
    offsets[p]=off;
    assert(m==(VkDeviceMemory)1 && off>=512 && off%256==0 && off+sizes.at(p)<=capacity+512);
    return VK_SUCCESS;
}
static const char *lsfg_f4t_compile_check() { return ++checks==stop?"budget":nullptr; }
static VkResult vkCreateShaderModule(VkDevice,const VkShaderModuleCreateInfo *c,void *,VkShaderModule *p) {
    assert(c->pCode[0]==0x07230203 && !modules); ++modules; return make(p);
}
static void vkDestroyShaderModule(VkDevice,VkShaderModule p,void *) { drop(p); --modules; }
static VkResult vkCreateComputePipelines(VkDevice,VkPipelineCache,unsigned,const VkComputePipelineCreateInfo *c,void *,VkPipeline *p) {
    assert(live.count(c->layout) && live.count(c->stage.module));
    if (stop==34 && checks==33) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    make(p); pipes.push_back(*p); return VK_SUCCESS;
}
static void vkDestroyPipeline(VkDevice,VkPipeline p,void *) {drop(p);}
static void vkCmdBindPipeline(VkCommandBuffer,VkPipelineBindPoint,VkPipeline p) { assert(live.count(p)); bound=p; }
static void vkCmdBindDescriptorSets(VkCommandBuffer,VkPipelineBindPoint,VkPipelineLayout,unsigned,unsigned,const VkDescriptorSet *p,unsigned,void *) {
    selected=*p;
}
static void vkCmdDispatch(VkCommandBuffer,unsigned x,unsigned y,unsigned z) {
    assert(x && y && z==1 && live.count(selected)); ++dispatches;
}
static void ps5vk_flush_cpu_cache(const void *,size_t) {}
#include "../lsfg4_chain.inc"

static void run(const char *path,unsigned profile,unsigned fail=0) {
    lsfg::ShaderPackV2 pack;
    assert(pack.verify(path));
    lsfg::v2::Chain c{};
    capacity=f5_lsfg4_pool(profile);
    assert(capacity==size_t(profile==0?12:profile==1?18:36)*1024*1024);
    checks=0; stop=fail; pipes.clear();
    bool ok=c.attach(pack,profile,nullptr,1,1,capacity,(VkImageView)1,(VkImageView)2,(VkImageView)3);
    assert(ok==!fail && !modules && checks==(fail==17?17:33));
    if (ok) {
        const unsigned count=profile==2?333:301;
        const unsigned heaps[]={8449792,14413056,32641536};
        assert(c.graph.heap==heaps[profile] && c.owned==(profile==2?253:228));
        unsigned dummy=0;
        for (unsigned j=0;j<c.graph.images;++j) if (c.images[j]) {
            if (!c.plan.sizes[j]) ++dummy;
            assert(offsets.at(c.images[j])==512+(c.plan.sizes[j]?c.plan.offsets[j]:c.graph.heap));
        }
        assert(dummy==1);
        assert(pipes.size()==33 && sets.size()==2*count);
        unsigned expectedState=0;
        for (unsigned i=0;i<12;++i) {
            bool hdr=i>=5, reset=i==0 || i==5, skip=i==3 || i==10;
            if (reset) { memset(mapping,1,c.plan.persistent); expectedState=0; }
            bool added=!skip && ((i>=2 && i<5) || i>=7);
            dispatches=updates=0;
            unsigned marks=0;
            assert(c.record(nullptr,i,0.5f,hdr,reset,skip,[&](bool g) {
                assert(g==added && dispatches==count-1); ++marks;
            })==added);
            assert(marks==1 && dispatches==count-1+added && updates==1u+added);
            assert(selected==sets.at(expectedState*count+dispatches-1));
            expectedState^=1;
            assert(c.state==expectedState);
            if (added) assert(bound==pipes.at(hdr?32:3));
            assert(ubo==c.graph.heap+256*(1+i%8));
            lsfg::v2::Chain::Params expect{0,0,0,unsigned(hdr),65536.f/c.graph.scale,0.5f,{}};
            assert(!memcmp(c.mapped+ubo,&expect,32));
            if (reset) for (unsigned j=0;j<c.plan.persistent;++j) assert(!c.mapped[j]);
        }
        printf("PASS profile %u, %u dispatches, %u heap bytes\n",profile,count,c.graph.heap);
    }
    c.destroy();
    assert(!mapping && live.empty() && sizes.empty() && sets.empty());
}
int main(int argc,char **argv) {
    assert(argc>=2);
    assert(f4t_v2_profile(false,false,false)==0 && f4t_v2_profile(true,false,false)==0 &&
           f4t_v2_profile(false,true,false)==1 && f4t_v2_profile(false,false,true)==2);
    for (int i=1;i<argc;++i) {
        for (unsigned p=0;p<3;++p) run(argv[i],p);
        run(argv[i],1,17); // stop at the budget guard
        run(argv[i],1,34); // fail creation of the final pipeline
    }
}
