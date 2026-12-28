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
#include "barrier.inc"
#include "../lsfg4_chain.inc"

using namespace lsfg::v2;
static Chain *lsfg4_chain;
constexpr unsigned F4S_MARKS = 3;
static struct { uint32_t at[F4S_MARKS]; } g_f4s_rec;
static struct { bool slots_bad; } g_f4t;
static unsigned exports;
static uint32_t f4s_rec_end(uint32_t *, uint32_t n, uint64_t, bool) { ++exports; return n; }
static void f4s_log(const char *, ...) {}
#include "export.inc"
static void verifySchedule(lsfg::ShaderPackV2 &pack,unsigned profile) {
    Plan plan;
    Planner planner;
    uint8_t *data=nullptr;
    assert(pack.graph(profile,plan,&data,&planner));
    auto g=record<Graph>(data);
    auto passes=reinterpret_cast<Pass *>(data+sizeof(Graph)+g.images*sizeof(Image));
    auto binds=reinterpret_cast<Bind *>(passes+g.passes);
    std::vector<Bind> serialBind(binds,binds+g.binds);
    auto conflict=[&](Bind a, Bind b) {
        if (a.kind!=2 && b.kind!=2) return false;
        auto i=a.image,j=b.image;
        return i==j || (plan.sizes[i] && plan.sizes[j] &&
            plan.offsets[i]<plan.offsets[j]+plan.sizes[j] &&
            plan.offsets[j]<plan.offsets[i]+plan.sizes[i]);
    };
    const unsigned count=g.passes/2;
    std::vector<unsigned> expected(g.binds);
    for (unsigned state=0; state<2; ++state) {
        unsigned groups=0,writer[maxImages]{};
        std::vector<Bind> open;
        for (unsigned t=state*count;t<(state+1)*count;++t) {
            auto p=passes[t];
            bool split=open.empty() || (p.list&1);
            for (unsigned j=p.first;j<p.first+p.count;++j) if (binds[j].kind) {
                for (auto a:open) split |= conflict(a,binds[j]);
                if (binds[j].kind==2) writer[binds[j].image]=j+1;
                expected[j]=writer[binds[j].image];
            }
            if (split) { ++groups; open.clear(); }
            for (unsigned j=p.first;j<p.first+p.count;++j) if (binds[j].kind) open.push_back(binds[j]);
        }
        assert(groups==(profile==2?315u:285u));
    }
    assert(planner.schedule(g,plan,passes,binds));
    for (unsigned state=0; state<2; ++state) {
        unsigned level=0,writer[maxImages]{},last=0;
        std::set<unsigned> seen;
        std::vector<Bind> open;
        for (unsigned t=state*count;t<(state+1)*count;++t) {
            auto p=passes[t];
            assert(p.list/2==state && seen.insert(p.first).second);
            if (p.level!=level) { assert(p.level==level+1); level=p.level; open.clear(); }
            else assert(p.first>last);
            last=p.first;
            for (unsigned j=p.first;j<p.first+p.count;++j) if (binds[j].kind) {
                auto b=binds[j];
                assert(b.image<g.images && b.kind==serialBind[j].kind);
                for (auto a:open) assert(!conflict(a,b));
                if (b.kind==2) {
                    for (unsigned k=0;k<g.images;++k)
                        if (conflict(b,Bind{1,0,uint16_t(k)})) writer[k]=~0u;
                    writer[b.image]=j+1;
                }
                assert(writer[b.image]==expected[j]);
            }
            for (unsigned j=p.first;j<p.first+p.count;++j) if (binds[j].kind) open.push_back(binds[j]);
        }
        assert(level==(profile==2?79u:72u));
    }
    free(data);
}

static void verifyExport(Chain &c,unsigned seq,unsigned groups) {
    auto &d=c.drains;
    assert(d.automatic && d.count==dispatches && d.barriers==groups);
    unsigned first=(c.state^1)*(c.graph.passes/2);
    for (unsigned i=0;i<d.count;++i)
        assert(d.keep[i]==(c.noBatch || i+1==d.count ||
               c.steps[first+i].pass.level!=c.steps[first+i+1].pass.level));
    std::vector<uint32_t> buf(9+3,0xaaaa);
    buf[0]=0xc0079300;
    for (unsigned i=0;i<d.count;++i)
        buf.insert(buf.end(),{0xc0017600,1,i,0xc0031500,1,1,1,0x41,0xc0004600,0x407,
            0xc0064900,0xc52d,0x20000000,8,1,i+1,0,0,0xc0079300,0x06000015,8,1,i+1,0,~0u,~0u,64});
    buf.resize(buf.size()+24,0xdead);
    uint32_t marks[]={3,3+27*d.count,3+27*d.count+8};
    const auto n=buf.size();
    auto saved=buf;
    assert(d.compact(buf.data(),n,seq+1,marks,3)==0 && buf==saved);
    buf[n-24-17]=0;
    auto corrupt=buf;
    assert(d.compact(buf.data(),n,seq,marks,3)==0 && buf==corrupt);
    buf=saved;
    for (unsigned word : {6u,7u,14u,15u,16u}) {
        buf[n-24-17+word] ^= word == 16 ? 64u : 1u;
        assert(!d.compact(buf.data(),n,seq,marks,3));
        buf=saved;
    }
    buf.erase(buf.begin()+12+10,buf.begin()+12+27); // partial flush only
    assert(!d.compact(buf.data(),buf.size(),seq,marks,3));
    // The production wrapper must stop before inserting timestamps or publishing.
    lsfg4_chain=&c;
    const auto frames=c.frames;
    exports=0;
    assert(d.pending && !f4t_rec_end(buf.data(),buf.size(),seq,true));
    assert(!exports && !d.pending && g_f4t.slots_bad && !c.frames);
    g_f4t.slots_bad=false;
    c.frames=frames;
    d.pending=true;
    buf=saved;
    memcpy(g_f4s_rec.at,marks,sizeof marks);
    unsigned size=f4t_rec_end(buf.data(),n,seq,true);
    assert(exports==1 && !d.pending && !g_f4t.slots_bad);
    memcpy(marks,g_f4s_rec.at,sizeof marks);
    lsfg4_chain=nullptr;
    if (!c.noBatch && d.count==301) {
        assert((d.count-groups)*17==3893 && n-size==4351);
    }
    assert(size==n-19*(d.count-groups) && marks[0]==3 && marks[1]==size-24-9 && marks[2]==marks[1]+8);
    unsigned at=12;
    for (unsigned i=0;i<d.count;++i) {
        assert(buf[at+2]==i && buf[at+3]==0xc0031500);
        at+=8;
        if (d.keep[i]) {
            assert(buf[at]==0xc0004600 && buf[at+1]==0x407 && f4_is_barrier(&buf[at+2]) && buf[at+7]==i+1);
            at+=19;
        }
    }
    assert(at==size-24 && buf[at]==0xdead);
    if (d.barriers==d.count) assert(saved==buf);
}

static void run(const char *path,unsigned profile,unsigned fail=0) {
    lsfg::ShaderPackV2 pack;
    assert(pack.verify(path));
    lsfg::v2::Chain c{};
    capacity=f5_lsfg4_pool(profile);
    assert(capacity==size_t(profile==0?12:profile==1?18:36)*1024*1024);
    if (!fail) verifySchedule(pack,profile);
    checks=0; stop=fail; pipes.clear();
    bool ok=c.attach(pack,profile,nullptr,1,1,capacity,(VkImageView)1,(VkImageView)2,(VkImageView)3);
    assert(ok==!fail && !modules && checks==(fail==17?17:33));
    if (ok) {
        const unsigned count=profile==2?333:301;
        const unsigned heaps[]={8451072,14209280,32469504};
        assert(c.graph.heap==heaps[profile] && c.owned==(profile==2?427:388));
        unsigned dummy=0;
        for (unsigned j=0;j<c.graph.images;++j) if (c.images[j]) {
            if (!c.plan.sizes[j]) ++dummy;
            assert(offsets.at(c.images[j])==512+(c.plan.sizes[j]?c.plan.offsets[j]:c.graph.heap));
        }
        assert(dummy==1);
        assert(pipes.size()==33 && sets.size()==2*count);
        unsigned expectedState=0;
        for (unsigned i=0;i<12;++i) {
            bool hdr=i>=5, reset=i==0 || i==5, skip=i==4 || i==10;
            if (reset) { memset(mapping,1,c.plan.persistent); expectedState=0; }
            bool added=!skip && ((i>=2 && i<5) || i>=7);
            c.noBatch=i>=8;
            dispatches=updates=0;
            unsigned marks=0;
            assert(c.record(nullptr,i,0.5f,hdr,reset,skip,[&](bool g) {
                assert(g==added && dispatches==count-1); ++marks;
            },3)==added);
            verifyExport(c,i,c.noBatch?dispatches:(profile==2?78:71)+added);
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
        printf("PASS profile %u, %u dispatches, %u barriers, %u heap bytes\n",profile,count,c.steps[count-1].pass.level,c.graph.heap);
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
