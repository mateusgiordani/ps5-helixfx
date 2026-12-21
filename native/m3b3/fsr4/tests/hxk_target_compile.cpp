// SPDX-License-Identifier: GPL-3.0-only
// Compile-only check for the target ABI. External callbacks remain undefined.
#include "../helixsr_k_byof.inc"
#include "../hxk_resources.h"
#include "../hxk_record.h"
namespace hxk {
struct TargetProbe {
    Resources resources;
    VkPhysicalDevice gpu;
    VkDevice device;
    uint64_t remaining;
    bool allocate(const HxkLayout& l) {
        return resources.allocate(gpu,device,l,remaining);
    }
    bool upload(uint64_t,const uint8_t*,uint32_t);
    bool compile(unsigned,const uint8_t*,size_t);
};
bool probeLoad(Model& m,const char* file,TargetProbe& backend,unsigned extent) {
    return load(m,file,backend,backend.remaining,extent);
}
void probeRecord(const Model& m,const Frame& f,const Slots& s,VkCommandBuffer cmd) {
    record(m,f,s,cmd,true);
}
}
