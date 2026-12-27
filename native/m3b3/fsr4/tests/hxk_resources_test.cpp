// SPDX-License-Identifier: GPL-3.0-only
#include "../hxk_resources.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main(int argc,char** argv) {
    assert(argc==2);
    HxkHeader h{};
    FILE* f=fopen(argv[1],"rb");
    assert(f && fread(&h,1,sizeof h,f)==sizeof h);
    assert(!fseek(f,0,SEEK_END) && hxk_header_ok(&h,ftell(f)));
    fclose(f);
    VkInstanceCreateInfo ci{};
    ci.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    VkInstance instance{};
    assert(vkCreateInstance(&ci,nullptr,&instance)==VK_SUCCESS);
    unsigned count=0;
    assert(vkEnumeratePhysicalDevices(instance,&count,nullptr)==VK_SUCCESS && count);
    std::vector<VkPhysicalDevice> devices(count);
    assert(vkEnumeratePhysicalDevices(instance,&count,devices.data())==VK_SUCCESS);
    auto gpu=devices.front();
    VkPhysicalDeviceProperties props{};
    for(auto d:devices) {
        vkGetPhysicalDeviceProperties(d,&props);
        if(props.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { gpu=d; break; }
    }
    vkGetPhysicalDeviceProperties(gpu,&props);
    printf("%s\n",props.deviceName);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,queues.data());
    float priority=1;
    VkDeviceQueueCreateInfo q{};
    q.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    q.queueCount=1; q.pQueuePriorities=&priority;
    while(q.queueFamilyIndex<count && !(queues[q.queueFamilyIndex].queueFlags&VK_QUEUE_COMPUTE_BIT))
        ++q.queueFamilyIndex;
    assert(q.queueFamilyIndex<count);
    VkDeviceCreateInfo dc{};
    dc.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dc.pQueueCreateInfos=&q; dc.queueCreateInfoCount=1;
    VkDevice d{};
    assert(vkCreateDevice(gpu,&dc,nullptr,&d)==VK_SUCCESS);
    hxk::Resources r;
    for(bool tiled:{false,true}) {
        assert(r.allocate(gpu,d,h,320ull<<20,tiled));
        const auto budget=r.charged;
        printf("color_attachment=%d bytes=%llu\n",int(tiled),(unsigned long long)budget);
        assert(!r.allocate(gpu,d,h,budget,tiled));
        r.release(); r.release();
        assert(!r.allocate(gpu,d,h,budget-1,tiled));
        assert(!r.dev && !r.charged && !r.images[6] && !r.buffers[0]);
        assert(r.allocate(gpu,d,h,budget,tiled));
        r.release();
    }
    // Hybrid's finish: +28.1 MiB for EASU's source, +42.2 MiB more for LS1. The caller's UBO slot is not an image.
    VkDeviceSize bytes[3]{};
    for(auto f:{hxk::Finish::none,hxk::Finish::easu,hxk::Finish::ls1}) {
        assert(r.allocate(gpu,d,h,320ull<<20,false,false,f));
        const auto budget=bytes[int(f)]=r.charged;
        assert(!!r.views[7]==(f!=hxk::Finish::none) && !!r.views[9]==(f==hxk::Finish::ls1));
        r.release();
        assert(!r.allocate(gpu,d,h,budget-1,false,false,f) && !r.images[9] && !r.memory[12]);
        assert(r.allocate(gpu,d,h,budget,false,false,f));
        r.release();
    }
    printf("finish: EASU +%llu, LS1 +%llu more\n",(unsigned long long)(bytes[1]-bytes[0]),(unsigned long long)(bytes[2]-bytes[1]));
    // Host drivers pad images. ps5vk's 256-byte rows give the exact sums.
    assert(bytes[1]-bytes[0]>=HXK_MID_BYTES && bytes[1]-bytes[0]<HXK_MID_BYTES+(1u<<20));
    assert(bytes[2]-bytes[1]>=HXK_LS1_BYTES-256 && bytes[2]-bytes[1]<HXK_LS1_BYTES+(1u<<20));
    vkDestroyDevice(d,nullptr);
    vkDestroyInstance(instance,nullptr);
}
