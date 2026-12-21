// SPDX-License-Identifier: GPL-3.0-only
// One synthetic inference, shared by the desktop and isolated console test.
enum hx_kind { HX_image,HX_view,HX_external,HX_layout,HX_pipe,HX_shader,HX_set,
               HX_img,HX_buf,HX_dispatch,HX_upload,HX_sampler,HX_clear,HX_fill,HX_copy,HX_buffer,HX_next };
struct hx_op { hx_kind kind; uint64_t args[8]; };
#include "helixsr_f4_data.h"
#ifndef HX_FRAMES
#define HX_FRAMES 1
#endif
#include "pattern.inc"
#ifdef HELIXSR_PROFILE
#ifdef HELIXSR_STEP
#error Profile mode submits an entire frame at once
#endif
#ifndef HELIXSR_PS5
#include <chrono>
#endif
// Fixed NCHW8 sequence: two scalar exposure targets (RG16 on this driver),
// two RGBA16 intermediates, and one RG16 history surface per frame.
static constexpr unsigned HX_STATE_BYTES=8+HX_OUT_W*HX_OUT_H*20;
#endif

#define HX_VK(call) do { VkResult result=(call); if(result!=VK_SUCCESS){ \
 HX_LOG("Vulkan failure %d on line %d\n",int(result),__LINE__);return __LINE__;}}while(0)

#ifdef HELIXSR_INLINE_CHECK
extern "C" uint32_t ps5vk_ps5_build_inline(VkCommandBuffer,uint32_t*,uint32_t,const void*,uint32_t,uint32_t*,uint32_t);
#endif
struct hx_replay {
    VkPhysicalDeviceMemoryProperties props;
    VkDevice dev;
    VkQueue queue;
    VkCommandPool pool;
    VkCommandBuffer cmd;
#ifdef HELIXSR_INLINE_CHECK
    // Record separately. Never submit this diagnostic command buffer.
    VkCommandBuffer probe;
    alignas(64) uint32_t probeMarker;
    uint32_t probeWords[16384];
#endif
    VkDescriptorPool descriptors;
    VkBuffer buffers[512];
    VkDeviceMemory allocations[512];
    VkImage images[512];
    VkImageView views[512];
    VkShaderModule shaders[512];
    VkSampler samplers[512];
    VkPipeline pipelines[512];
    VkPipelineLayout layouts[512];
    VkDescriptorSetLayout sets[512];
    TestBuffer input,output;
    VkImage target;
#ifdef HELIXSR_RGB_CONTROL
#include "rgb_control.inc"
#endif
#ifdef HELIXSR_PROFILE
    TestBuffer state;
#ifndef HELIXSR_PS5
    // Optional desktop control: supply only the previous RGBA history image.
    const unsigned char *historyControl=nullptr;
    TestBuffer controlUpload;
#endif
    unsigned imageForView[512]{};
    VkFormat originalFormat[512]{};
    VkExtent3D extent[512]{};
    unsigned exposure[2]{}, rgba[2]{}, history=0;
    unsigned nExposure=0,nRgba=0,firstPass=0;
#ifdef HELIXSR_TIMESTAMPS
    VkQueryPool queries{};
    double tickNs=0;
    uint64_t tickMask=0;
    unsigned pipelineIds[HX_COUNT]{};

    int initTimers(VkPhysicalDevice gpu,unsigned family){
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu,&props);
        tickNs=props.limits.timestampPeriod;
        uint32_t n=0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,nullptr);
        VkQueueFamilyProperties families[32]{};
        if(!n||n>32||family>=n||!(tickNs>0))return __LINE__;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu,&n,families);
        const auto bits=families[family].timestampValidBits;
        if(!bits||bits>64)return __LINE__;
        tickMask=~uint64_t(0)>>(64-bits);
        VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        ci.queryType=VK_QUERY_TYPE_TIMESTAMP;
        ci.queryCount=HX_COUNT+1;
        HX_VK(vkCreateQueryPool(dev,&ci,nullptr,&queries));
        HX_LOG("GPU timer period %.4f ns, valid bits %u\n",tickNs,bits);
        return 0;
    }

    int reportTimers(unsigned frame,unsigned count){
#ifdef HELIXSR_EDGES
        uint64_t pair[2]{};
        HX_VK(vkGetQueryPoolResults(dev,queries,0,2,sizeof(pair),pair,sizeof(uint64_t),
                                    VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
        auto delta=(pair[1]-pair[0])&tickMask;
        if(!delta)return __LINE__;
        HX_LOG("GPU frame %u total %.3f us (%u passes) endpoints only\n",frame,delta*tickNs/1000.,count);
        return 0;
#else
        uint64_t ticks[HX_COUNT+1]{};
        HX_VK(vkGetQueryPoolResults(dev,queries,0,count+1,sizeof(ticks),ticks,sizeof(uint64_t),
                                    VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT));
        const auto span=(ticks[count]-ticks[0])&tickMask;
        uint64_t sum=0;
        for(unsigned i=0;i<count;++i){
            auto elapsed=(ticks[i+1]-ticks[i])&tickMask;
            if(elapsed>span-sum)return __LINE__;
            sum+=elapsed;
            HX_LOG("GPU frame %u pass %u pipeline %u: %.3f us\n",frame,i,pipelineIds[i],elapsed*tickNs/1000.);
        }
        if(!span||sum!=span)return __LINE__;
        HX_LOG("GPU frame %u total %.3f us (%u passes)\n",frame,span*tickNs/1000.,count);
#endif
        return 0;
    }
#endif

    static uint64_t now(){
#ifdef HELIXSR_PS5
        return tsc();
#else
        using namespace std::chrono;
        return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
#endif
    }

#ifdef HELIXSR_BATCH_AB
    bool batched=false;
    unsigned pendingPasses=0;
    uint64_t queueNs=0;
    unsigned submissions=0;
#endif
#ifdef HELIXSR_FENCE_AB
    VkFence completion=VK_NULL_HANDLE;
    bool useFence=false;
#endif
    int flush(unsigned frame,unsigned count,bool restart=true){
        HX_VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        if(count)HX_LOG("Submitting frame %u with %u passes\n",frame,count);
        VkFence fence=VK_NULL_HANDLE;
#ifdef HELIXSR_FENCE_AB
        // Change only the compute submission. Setup and readback stay identical.
        if(count && useFence){
            fence=completion;
            HX_VK(vkResetFences(dev,1,&fence));
        }
#endif
        const auto start=now();
        HX_VK(vkQueueSubmit(queue,1,&submit,fence));
#ifdef HELIXSR_BENCH
        const auto submitted=now();
#endif
#ifdef HELIXSR_FENCE_AB
        if(fence!=VK_NULL_HANDLE){
            HX_VK(vkWaitForFences(dev,1,&fence,VK_TRUE,5000000000ull));
        }else
#endif
        {
            HX_VK(vkQueueWaitIdle(queue));
        }
        const auto end=now();
#ifdef HELIXSR_PS5
        const auto ns=TSC_NS(start,end);
#else
        const auto ns=end-start;
#endif
#ifdef HELIXSR_BENCH
#ifdef HELIXSR_PS5
        const auto submitNs=TSC_NS(start,submitted),idleNs=TSC_NS(submitted,end);
#else
        const auto submitNs=submitted-start,idleNs=end-submitted;
#endif
#ifdef HELIXSR_BATCH_AB
        queueNs+=ns;
        ++submissions;
        if(!restart){
            if(submissions!=(batched?1u:3u))return __LINE__;
            HX_LOG("Queue frame %u calls %u total %llu ns\n",frame,submissions,(unsigned long long)queueNs);
            submissions=0;
            queueNs=0;
        }
#endif
        if(count)HX_LOG("Frame %u queue split: submit %llu ns idle %llu ns total %llu ns\n",
                        frame,(unsigned long long)submitNs,(unsigned long long)idleNs,(unsigned long long)ns);
#endif
        if(count)HX_LOG("Frame %u submit and wait: %llu us\n",frame,(unsigned long long)(ns/1000));
#ifdef HELIXSR_TIMESTAMPS
        if(count){
            if(int rc=reportTimers(frame,count))return rc;
        }
#endif
        if(!restart)return 0;
        HX_VK(vkResetCommandBuffer(cmd,0));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        HX_VK(vkBeginCommandBuffer(cmd,&begin));
        barrier();
        return 0;
    }

#if defined(HELIXSR_EDGES) && (!defined(HELIXSR_LEAN) || !defined(HELIXSR_TIMESTAMPS))
#error Endpoint timing requires lean timestamp mode
#endif
#ifdef HELIXSR_CPU_RECORD
    uint64_t recordStart=0;
#endif
    int finishFrame(unsigned frame,unsigned pass){
#ifdef HELIXSR_INLINE_CHECK
        HX_VK(vkEndCommandBuffer(probe));
        constexpr uint32_t capacity=16384-25-8;
        const uint32_t n=ps5vk_ps5_build_inline(probe,probeWords,capacity,nullptr,0,&probeMarker,frame+1);
        unsigned found=0;
        for(unsigned pos=0;pos+17<=n;){
            const auto *w=probeWords+pos;
            // Match ViceFX f4_is_barrier without modifying the stream.
            if(w[0]==0xc0064900u && w[1]==0x0000c52du && w[2]==0x20000000u &&
               w[8]==0xc0079300u && (w[9]|0x100u)==0x06000115u &&
               w[10]==w[3] && w[11]==w[4] && w[12]==w[5] && !w[13]){
                ++found;pos+=17;
            }else ++pos;
        }
        HX_LOG("Inline check frame %u words %u capacity %u barriers %u passes %u\n",
               frame,n,capacity,found,pass-firstPass);
#endif
#ifdef HELIXSR_CPU_RECORD
        const auto recordedNs=now()-recordStart;
        HX_LOG("CPU recording frame %u: %llu ns\n",frame,(unsigned long long)recordedNs);
#endif
#ifdef HELIXSR_LEAN
        if(pass<=firstPass)return __LINE__;
#ifdef HELIXSR_EDGES
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,1);
#endif
#else
        if(pass<=firstPass||nExposure!=2||nRgba!=2||!history)return __LINE__;
#endif
#ifdef HELIXSR_BATCH_AB
        pendingPasses=batched?pass-firstPass:0;
        if(!batched)
#endif
        {
            if(int rc=flush(frame,pass-firstPass))return rc;
        }
        firstPass=pass;
#ifndef HELIXSR_LEAN
        unsigned offset=frame*HX_STATE_BYTES;
        const unsigned slots[]={exposure[0],exposure[1],rgba[0],rgba[1],history};
        for(unsigned j=0;j<5;++j){
            const unsigned w=j<2?1:HX_OUT_W,h=j<2?1:HX_OUT_H;
            if(extent[slots[j]].width!=w||extent[slots[j]].height!=h)return __LINE__;
            auto r=region(w,h);
            r.bufferOffset=offset;
            vkCmdCopyImageToBuffer(cmd,images[slots[j]],VK_IMAGE_LAYOUT_GENERAL,state.buffer,1,&r);
            offset+=w*h*(j==2||j==3?8:4);
        }
        nRgba=history=0;
#endif
        return 0;
    }
#endif

    uint64_t imageBytes=0,bufferBytes=0,externalBytes=0;
    uint64_t resourceBytes[512]{};
    uint64_t memoryTypeBytes[VK_MAX_MEMORY_TYPES]{};
    bool allocate(unsigned key,VkMemoryRequirements req,bool host){
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        unsigned flags=host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : 0;
        // Favor local VRAM for large scratch buffers, even when mapped.
#ifdef HELIXSR_FIRST_COMPATIBLE
        for(unsigned i=0;i<props.memoryTypeCount;i++){
#else
        for(unsigned pass=0;pass<2;pass++)for(unsigned i=0;i<props.memoryTypeCount;i++){
            bool local=(props.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)!=0;
            if(local!=(pass==0))continue;
#endif
            if(!(req.memoryTypeBits&(1u<<i))||(props.memoryTypes[i].propertyFlags&flags)!=flags)continue;
            ai.memoryTypeIndex=i;
            if(!vkAllocateMemory(dev,&ai,nullptr,&allocations[key])){
                memoryTypeBytes[i]+=req.size;
                resourceBytes[key]=req.size;
                (host?bufferBytes:imageBytes)+=req.size;
                return true;
            }
        }
        HX_LOG("Allocation failed for resource %u\n",key);
        return false;
    }

    void barrier(){ recordBarrier(cmd); }
    void recordBarrier(VkCommandBuffer cmd){
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&b,0,nullptr,0,nullptr);
    }

#ifdef HELIXSR_MVLO_TEST
    uint64_t firstHash=0;
    int verifyOutput(unsigned frame){
        uint64_t hash=14695981039346656037ull;
        unsigned invalid=0;
        const auto *pixels=output.words;
        uint16_t lo=65535,hi=0;
        for(unsigned i=0;i<HX_OUT_W*HX_OUT_H*4;++i){
            const uint16_t x=pixels[i];
            if((x&0x7c00)==0x7c00)++invalid;
            if(i%4==0){if(x<lo)lo=x;if(x>hi)hi=x;}
#ifdef HELIXSR_RGB_CONTROL
            if(i%4==3){
                constexpr uint16_t expected[]={0,0x3400,0x3800,0x3a00,0x3c00};
                if(frame>=5 || x!=expected[frame])++invalid;
                continue;
            }
#endif
            hash=(hash^x)*1099511628211ull;
        }
        if(!frame)firstHash=hash;
        bool ok=!invalid && hi!=lo && (frame+1!=HX_FRAMES || hash==firstHash);
#if defined(HELIXSR_HISTORY_CONTROL) && defined(HELIXSR_RGB_CONTROL)
        if(frame==3 && hash!=firstHash)ok=false;
        HX_LOG("History RGB frame %u alpha errors or nonfinite %u initial RGB match %u\n",frame,invalid,unsigned(hash==firstHash));
#endif
        HX_LOG("MVLO output %u %s invalid %u\n",frame,ok?"valid":"failed",invalid);
        return ok?0:__LINE__;
    }
#elif defined(HELIXSR_EMBEDDED)
    void checkOutput(){
        const auto *pixels=reinterpret_cast<const unsigned char*>(output.words);
        for(unsigned frame=0;frame<HX_FRAMES;++frame){
            uint64_t hash=14695981039346656037ull;
            for(unsigned i=0;i<HX_OUT_W*HX_OUT_H*8;++i)hash=(hash^*pixels++)*1099511628211ull;
            HX_LOG("PS5 baseline frame %u checksum %s\n",frame,hash==hx_expected[frame]?"matched":"different");
        }
    }
#endif

    int run(VkPhysicalDevice gpu,VkDevice device,unsigned family,const unsigned char *data){
        uint32_t checksum=2166136261u;
        for(unsigned i=0;i<HX_BYTES;i++)checksum=(checksum^data[i])*16777619u;
        if(checksum!=HX_FNV){HX_LOG("Frame checksum mismatch\n");return __LINE__;}
        dev=device;
        vkGetPhysicalDeviceMemoryProperties(gpu,&props);
        vkGetDeviceQueue(dev,family,0,&queue);
#ifdef HELIXSR_TIMESTAMPS
        if(int rc=initTimers(gpu,family))return rc;
#endif
        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.queueFamilyIndex=family;
        pci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        HX_VK(vkCreateCommandPool(dev,&pci,nullptr,&pool));
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool=pool;ca.commandBufferCount=1;
        HX_VK(vkAllocateCommandBuffers(dev,&ca,&cmd));
#ifdef HELIXSR_INLINE_CHECK
        HX_VK(vkAllocateCommandBuffers(dev,&ca,&probe));
#endif
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        HX_VK(vkBeginCommandBuffer(cmd,&begin));
        VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,256},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,256},
            {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,64},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,64},{VK_DESCRIPTOR_TYPE_SAMPLER,64}};
        VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dp.maxSets=HX_COUNT;dp.poolSizeCount=5;dp.pPoolSizes=sizes;
        HX_VK(vkCreateDescriptorPool(dev,&dp,nullptr,&descriptors));
        constexpr unsigned frameBytes=HX_OUT_W*HX_OUT_H*8;
#ifdef HELIXSR_MVLO_TEST
        constexpr unsigned readbackFrames=1;
#else
        constexpr unsigned readbackFrames=HX_FRAMES;
#endif
        if(!input.init(dev,props,HX_W*HX_H*8)||!output.init(dev,props,frameBytes*readbackFrames))return __LINE__;
#if defined(HELIXSR_PROFILE) && !defined(HELIXSR_LEAN)
        if(!state.init(dev,props,HX_STATE_BYTES*HX_FRAMES))return __LINE__;
#ifndef HELIXSR_PS5
        if(historyControl&&!controlUpload.init(dev,props,frameBytes))return __LINE__;
#endif
#endif
#ifdef HELIXSR_BENCH
#ifdef HELIXSR_FENCE_AB
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        HX_VK(vkCreateFence(dev,&fci,nullptr,&completion));
#endif
        for(unsigned round=0;round<12;++round){
            if(round){
#ifdef HELIXSR_PS5
                for(unsigned j=0;j<(round==1?240u:4u);++j)usleep(500000);
#endif
                HX_VK(vkResetCommandBuffer(cmd,0));
                HX_VK(vkResetDescriptorPool(dev,descriptors,0));
                HX_VK(vkBeginCommandBuffer(cmd,&begin));
                barrier();
                firstPass=0;
            }
#ifdef HELIXSR_BATCH_AB
            batched=(round%2)!=0;
#endif
            HX_LOG("Benchmark round %u\n",round);
#ifdef HELIXSR_FENCE_AB
            // Warm both modes, then alternate the first mode in each pair.
            useFence=(round%2)^(round>=2?((round-2)/2)%2:0);
            HX_LOG("Compute sync %s\n",useFence?"fence":"idle");
#endif
#endif
        input.pattern(HX_W,HX_H);
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VkDescriptorSetLayoutBinding bindings[32]{};
        unsigned nb=0,pass=0,frame=0;
        VkDescriptorSet ds{};
        for(const auto &op:hx_plan){
            auto a=op.args;
            unsigned k=unsigned(a[0]);
            if(k>=512)return __LINE__;
#ifdef HELIXSR_BENCH
            if(round && (op.kind==HX_buffer || op.kind==HX_image || op.kind==HX_view ||
                         op.kind==HX_shader || op.kind==HX_sampler || op.kind==HX_layout ||
                         op.kind==HX_pipe))continue;
#endif
            switch(op.kind){
            case HX_next:{
                if(!target||k!=frame+1||k>=HX_FRAMES)return __LINE__;
#ifdef HELIXSR_PROFILE
                if(int rc=finishFrame(frame,pass))return rc;
#endif
                auto out=region(HX_OUT_W,HX_OUT_H);
                out.bufferOffset=(frame%readbackFrames)*frameBytes;
#ifdef HELIXSR_RGB_CONTROL
                if(int rc=composeRgb(frame))return rc;
                vkCmdCopyImageToBuffer(cmd,rgbDest,VK_IMAGE_LAYOUT_GENERAL,output.buffer,1,&out);
#else
                vkCmdCopyImageToBuffer(cmd,target,VK_IMAGE_LAYOUT_GENERAL,output.buffer,1,&out);
#endif
#ifdef HELIXSR_BATCH_AB
                if(int rc=flush(frame,pendingPasses,false))return rc;
#else
                HX_VK(vkEndCommandBuffer(cmd));
                VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
                HX_VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
                HX_VK(vkQueueWaitIdle(queue));
#endif
#ifdef HELIXSR_MVLO_TEST
                if(int rc=verifyOutput(frame))return rc;
#endif
                // Only recycle per-frame objects. Keep the history images and pipelines.
                HX_VK(vkResetCommandBuffer(cmd,0));
                HX_VK(vkResetDescriptorPool(dev,descriptors,0));
                frame=k;
                HX_LOG("Starting frame %u/%u after %u passes\n",frame+1,unsigned(HX_FRAMES),pass);
                input.pattern(HX_W,HX_H,unsigned(a[1]));
                HX_VK(vkBeginCommandBuffer(cmd,&begin));
                barrier();
                auto src=region(HX_W,HX_H);
                vkCmdCopyBufferToImage(cmd,input.buffer,images[a[2]],VK_IMAGE_LAYOUT_GENERAL,1,&src);
#if defined(HELIXSR_PROFILE) && !defined(HELIXSR_PS5)
                if(historyControl){
                    memcpy(controlUpload.words,historyControl+(frame-1)*HX_STATE_BYTES+8+frameBytes,frameBytes);
                    auto prev=region(HX_OUT_W,HX_OUT_H);
                    vkCmdCopyBufferToImage(cmd,controlUpload.buffer,images[rgba[1]],VK_IMAGE_LAYOUT_GENERAL,1,&prev);
                }
#endif
                barrier();
                break;}
            case HX_buffer:{
                VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
                ci.size=a[1];ci.usage=a[2];
                HX_VK(vkCreateBuffer(dev,&ci,nullptr,&buffers[k]));
                VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,buffers[k],&req);
                if(!allocate(k,req,true))return __LINE__;
                HX_VK(vkBindBufferMemory(dev,buffers[k],allocations[k],0));
                break;}
            case HX_image:{
                VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
                ci.imageType=VK_IMAGE_TYPE_2D;ci.extent={unsigned(a[1]),unsigned(a[2]),1};
                // ps5vk supports R16F sampling but not storage. Keep the scalar
                // in R of an RG16F image for this formatless storage chain.
                ci.format=a[3]==VK_FORMAT_R16_SFLOAT ? VK_FORMAT_R16G16_SFLOAT : VkFormat(a[3]);
#ifdef HELIXSR_PROFILE
                originalFormat[k]=VkFormat(a[3]);
                extent[k]=ci.extent;
                if(a[1]==1&&a[2]==1&&originalFormat[k]==VK_FORMAT_R16_SFLOAT){
                    if(nExposure>=2)return __LINE__;
                    exposure[nExposure++]=k;
                }
#endif
                ci.usage=a[4];ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
                HX_LOG("Image %u: %ux%u format %u -> %u usage %u\n",k,ci.extent.width,ci.extent.height,
                       unsigned(a[3]),unsigned(ci.format),unsigned(ci.usage));
                HX_VK(vkCreateImage(dev,&ci,nullptr,&images[k]));
                VkMemoryRequirements req;vkGetImageMemoryRequirements(dev,images[k],&req);
                if(!allocate(k,req,false))return __LINE__;
                HX_VK(vkBindImageMemory(dev,images[k],allocations[k],0));
                VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
                b.image=images[k];b.newLayout=VK_IMAGE_LAYOUT_GENERAL;b.subresourceRange=range;
                b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
                b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
                vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
                break;}
            case HX_view:{
                VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                ci.image=images[a[1]];ci.viewType=VK_IMAGE_VIEW_TYPE_2D;
                ci.format=a[2]==VK_FORMAT_R16_SFLOAT ? VK_FORMAT_R16G16_SFLOAT : VkFormat(a[2]);
                ci.subresourceRange=range;
                HX_VK(vkCreateImageView(dev,&ci,nullptr,&views[k]));
#ifdef HELIXSR_PROFILE
                imageForView[k]=unsigned(a[1]);
#endif
                break;}
            case HX_external:{
                auto im=images[a[1]];
                externalBytes+=resourceBytes[a[1]]; resourceBytes[a[1]]=0;
                if(k==3)target=im;
                if(k==0){
                    auto r=region(HX_W,HX_H);
                    vkCmdCopyBufferToImage(cmd,input.buffer,im,VK_IMAGE_LAYOUT_GENERAL,1,&r);
                }else{
                    VkClearColorValue v{};
#ifdef HELIXSR_HISTORY_CONTROL
                    if(k==1)v.float32[0]=0.25f;
                    if(k==2){v.float32[0]=2.f;v.float32[1]=-1.f;}
#else
                    if(k==1)v.float32[0]=0.5f;
#endif
                    vkCmdClearColorImage(cmd,im,VK_IMAGE_LAYOUT_GENERAL,&v,1,&range);
                }
                barrier();break;}
            case HX_shader:{
                VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                ci.codeSize=a[1];ci.pCode=reinterpret_cast<const uint32_t*>(data+a[2]);
                HX_VK(vkCreateShaderModule(dev,&ci,nullptr,&shaders[k]));break;}
            case HX_sampler:{
                VkSamplerCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
                ci.magFilter=ci.minFilter=VkFilter(a[1]);
                ci.addressModeU=ci.addressModeV=ci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
                HX_VK(vkCreateSampler(dev,&ci,nullptr,&samplers[k]));break;}
            case HX_layout:
                if(nb>=32)return __LINE__;
                bindings[nb++]={k,VkDescriptorType(a[1]),unsigned(a[2]),VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
                break;
            case HX_pipe:{
                HX_LOG("Creating pipeline %u, wave %u\n",k,unsigned(a[2]));
                VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
                li.bindingCount=nb;li.pBindings=bindings;nb=0;
                HX_VK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&sets[k]));
                VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
                pi.setLayoutCount=1;pi.pSetLayouts=&sets[k];
                HX_VK(vkCreatePipelineLayout(dev,&pi,nullptr,&layouts[k]));
                VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
#ifdef HELIXSR_PS5
                // ps5vk advertises a fixed subgroup size and no subgroup size control.
                if(a[2]!=64)return __LINE__;
#else
                VkPipelineShaderStageRequiredSubgroupSizeCreateInfo wave{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO};
                wave.requiredSubgroupSize=a[2];ci.stage.pNext=&wave;
#endif
                ci.layout=layouts[k];ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=shaders[a[1]];ci.stage.pName="main";
                HX_LOG("Compiling pipeline %u\n",k);
#ifdef HELIXSR_PS5
                // Match ViceFX F1/F4. Leave the compiler allocation scope even on error.
                size_t capacity,used,live,peak;
                unsigned long long allocations_count,misses;
                lsfg_heap_arena_stats(&capacity,&used,&live,&peak,&allocations_count,&misses);
                HX_LOG("Compiler arena before %u: %zu/%zu KiB, misses %llu\n",
                       k,used>>10,capacity>>10,misses);
                if(!capacity)return __LINE__;
                lsfg_heap_scope(1);
#endif
                VkResult compiled=vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipelines[k]);
#ifdef HELIXSR_PS5
                lsfg_heap_scope(-1);
                lsfg_heap_arena_stats(&capacity,&used,&live,&peak,&allocations_count,&misses);
                HX_LOG("Compiler arena after %u: %zu/%zu KiB, live %zu KiB, peak %zu KiB, misses %llu\n",
                       k,used>>10,capacity>>10,live>>10,peak>>10,misses);
#endif
                HX_VK(compiled);
                HX_LOG("Pipeline %u ready\n",k);
                break;}
            case HX_set:{
                VkDescriptorSetAllocateInfo si{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
                si.descriptorPool=descriptors;si.descriptorSetCount=1;si.pSetLayouts=&sets[k];
                HX_VK(vkAllocateDescriptorSets(dev,&si,&ds));break;}
            case HX_img:case HX_buf:{
                VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w.dstSet=ds;w.dstBinding=k;w.dstArrayElement=a[1];w.descriptorCount=1;w.descriptorType=VkDescriptorType(a[2]);
                VkDescriptorBufferInfo bi{buffers[a[3]],a[4],a[5]};
                VkDescriptorImageInfo ii{samplers[a[3]],views[a[3]],VK_IMAGE_LAYOUT_GENERAL};
#if defined(HELIXSR_PROFILE) && !defined(HELIXSR_LEAN)
                if(w.descriptorType==VK_DESCRIPTOR_TYPE_STORAGE_IMAGE){
                    unsigned image=imageForView[a[3]];
                    if(images[image]!=target&&originalFormat[image]==VK_FORMAT_R16G16B16A16_SFLOAT){
                        if(nRgba>=2)return __LINE__;
                        rgba[nRgba++]=image;
                    }else if(originalFormat[image]==VK_FORMAT_R16G16_SFLOAT){
                        if(history)return __LINE__;
                        history=image;
                    }
                }
#endif
                if(op.kind==HX_buf)w.pBufferInfo=&bi;else w.pImageInfo=&ii;
                vkUpdateDescriptorSets(dev,1,&w,0,nullptr);break;}
            case HX_upload:{
                void *dst=nullptr;
                HX_VK(vkMapMemory(dev,allocations[k],0,a[1]+a[3],0,&dst));
                memcpy(static_cast<unsigned char*>(dst)+a[3],data+a[2],a[1]);vkUnmapMemory(dev,allocations[k]);break;}
            case HX_clear:{
                VkClearColorValue v{};for(unsigned j=0;j<4;j++)v.uint32[j]=a[j+1];
                vkCmdClearColorImage(cmd,images[k],VK_IMAGE_LAYOUT_GENERAL,&v,1,&range);
                barrier();break;}
            case HX_fill:
                vkCmdFillBuffer(cmd,buffers[k],a[1],a[2],a[3]);barrier();break;
            case HX_copy:{
                VkBufferCopy r{a[2],a[3],a[4]};
                vkCmdCopyBuffer(cmd,buffers[k],buffers[a[1]],1,&r);barrier();break;}
            case HX_dispatch:
#ifdef HELIXSR_PROFILE
                if(pass==firstPass){
#ifdef HELIXSR_BATCH_AB
                    if(!batched)
#endif
                    {
                        if(int rc=flush(frame,0))return rc;
                    }
#ifdef HELIXSR_TIMESTAMPS
#ifdef HELIXSR_CPU_RECORD
                    recordStart=now();
#endif
                    vkCmdResetQueryPool(cmd,queries,0,HX_COUNT+1);
                    vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,0);
#endif
                }
#endif
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelines[k]);
                vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layouts[k],0,1,&ds,0,nullptr);
#ifdef HELIXSR_INLINE_CHECK
                if(pass==firstPass){
                    HX_VK(vkResetCommandBuffer(probe,0));
                    HX_VK(vkBeginCommandBuffer(probe,&begin));
                }
                vkCmdBindPipeline(probe,VK_PIPELINE_BIND_POINT_COMPUTE,pipelines[k]);
                vkCmdBindDescriptorSets(probe,VK_PIPELINE_BIND_POINT_COMPUTE,layouts[k],0,1,&ds,0,nullptr);
                vkCmdDispatch(probe,a[1],a[2],a[3]);
                recordBarrier(probe);
#endif
                vkCmdDispatch(cmd,a[1],a[2],a[3]);barrier();++pass;
#if defined(HELIXSR_TIMESTAMPS) && !defined(HELIXSR_EDGES)
                pipelineIds[pass-firstPass-1]=k;
                vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,queries,pass-firstPass);
#endif
#ifdef HELIXSR_STEP
                HX_LOG("Submitting pass %u/%u\n",pass,HX_COUNT);
                HX_VK(vkEndCommandBuffer(cmd));
                {
                    VkSubmitInfo step{VK_STRUCTURE_TYPE_SUBMIT_INFO};
                    step.commandBufferCount=1;step.pCommandBuffers=&cmd;
                    HX_VK(vkQueueSubmit(queue,1,&step,VK_NULL_HANDLE));
                    HX_VK(vkQueueWaitIdle(queue));
                }
                HX_VK(vkResetCommandBuffer(cmd,0));
                HX_VK(vkBeginCommandBuffer(cmd,&begin));
                barrier();
#endif
                break;
            }
        }
        if(!target||pass!=HX_COUNT||frame+1!=HX_FRAMES)return __LINE__;
#ifdef HELIXSR_PROFILE
        if(int rc=finishFrame(frame,pass))return rc;
#endif
        auto r=region(HX_OUT_W,HX_OUT_H);
        r.bufferOffset=(frame%readbackFrames)*frameBytes;
#ifdef HELIXSR_RGB_CONTROL
        if(int rc=composeRgb(frame))return rc;
        vkCmdCopyImageToBuffer(cmd,rgbDest,VK_IMAGE_LAYOUT_GENERAL,output.buffer,1,&r);
#else
        vkCmdCopyImageToBuffer(cmd,target,VK_IMAGE_LAYOUT_GENERAL,output.buffer,1,&r);
#endif
#ifdef HELIXSR_BATCH_AB
        if(int rc=flush(frame,pendingPasses,false))return rc;
#else
        HX_VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        HX_LOG("Submitting final command buffer (%u passes total)\n",pass);
        HX_VK(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE));
        HX_VK(vkQueueWaitIdle(queue));
#endif
#ifdef HELIXSR_MVLO_TEST
        if(int rc=verifyOutput(frame))return rc;
#endif
#ifdef HELIXSR_BENCH
#ifdef HELIXSR_EMBEDDED
        checkOutput();
#endif
        }
#endif
#ifdef HELIXSR_LEAN
        for(unsigned i=0;i<props.memoryTypeCount;i++)if(memoryTypeBytes[i])
            HX_LOG("Memory type %u flags %x bytes %llu\n",i,props.memoryTypes[i].propertyFlags,(unsigned long long)memoryTypeBytes[i]);
        HX_LOG("Vulkan allocations internal_images=%llu buffers=%llu external=%llu staging=%llu bytes\n",
            (unsigned long long)(imageBytes-externalBytes),(unsigned long long)bufferBytes,
            (unsigned long long)externalBytes,(unsigned long long)(input.allocationBytes+output.allocationBytes));
#endif
#ifdef HELIXSR_TIMESTAMPS
#ifdef HELIXSR_FENCE_AB
        vkDestroyFence(dev,completion,nullptr);
#endif
        vkDestroyQueryPool(dev,queries,nullptr);
#endif
        return 0;
    }
};
#undef HX_VK

