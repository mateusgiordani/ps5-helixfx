// SPDX-License-Identifier: GPL-3.0-only
// Model E worker for a dedicated F4 build. F4 owns the ring, command buffers,
// render callback, pipeline handles, variant lifetime and image-key checks.
static struct {
    VkBuffer buffers[512];
    VmaAllocation ba[512], ia[512];
    VkImage images[512];
    VkImageView views[512];
    VkSampler nearest;
    VkDescriptorSet sets[F4_RING][24];
    VkDescriptorSet initial[24];
    uint64_t origin;
} hx_live;

static void hx_release()
{
    for (const auto &b : hx_buffers)
        if (hx_live.buffers[b.id])
            vmaDestroyBuffer(g_f4.va, hx_live.buffers[b.id], hx_live.ba[b.id]);
    for (const auto &im : hx_images) {
        unsigned k=im.id;
        if (hx_live.views[k]) vkDestroyImageView(g_f4.dev,hx_live.views[k],nullptr);
        if (hx_live.images[k]) vmaDestroyImage(g_f4.va,hx_live.images[k],hx_live.ia[k]);
    }
    if (hx_live.nearest) vkDestroySampler(g_f4.dev,hx_live.nearest,nullptr);
    memset(&hx_live,0,sizeof(hx_live));
}

static bool hx_resources()
{
    VkSamplerCreateInfo sc={VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.addressModeU=sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(g_f4.dev,&sc,nullptr,&hx_live.nearest)!=VK_SUCCESS) return false;
    for (const auto &b : hx_buffers) {
        void *ptr=nullptr;
        if (!f4_buffer(b.size,b.usage,&hx_live.buffers[b.id],&hx_live.ba[b.id],&ptr,"HelixSR buffer")) return false;
        if (b.data) memcpy(ptr,b.data,b.size);
        else memset(ptr,0,b.size);
        ps5vk_flush_cpu_cache(ptr,b.size);
    }
    for (const auto &im : hx_images) {
        unsigned k=im.id;
        if (!f4_image(im.w,im.h,VkFormat(im.fmt),true,true,&hx_live.images[k],
                      &hx_live.ia[k],&hx_live.views[k],"HelixSR history")) return false;
        void *ptr=nullptr;
        if (vmaMapMemory(g_f4.va,hx_live.ia[k],&ptr)!=VK_SUCCESS) return false;
        VkMemoryRequirements req={};
        vkGetImageMemoryRequirements(g_f4.dev,hx_live.images[k],&req);
        memset(ptr,0,req.size);
        ps5vk_flush_cpu_cache(ptr,req.size);
        vmaUnmapMemory(g_f4.va,hx_live.ia[k]);
    }
    for (unsigned i=0;i<F4_RING;i++)
        if (!f4_buffer(8192,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,&g_f4.ubo[i],
                       &g_f4.ubo_a[i],&g_f4.ubo_map[i],"HelixSR constants")) return false;
    hx_live.origin=__atomic_load_n(&g_f4_use,__ATOMIC_ACQUIRE);
    return true;
}

static bool hx_descriptors(unsigned slot,unsigned phase,VkDescriptorSet *sets)
{
    const HxPlan &p=hx_plans[phase];
    for (unsigned j=0;j<p.count;j++) {
        const HxDispatch &job=hx_dispatches[p.start+j];
        VkDescriptorSetAllocateInfo ai={VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool=g_f4.dpool;
        ai.descriptorSetCount=1;
        ai.pSetLayouts=&g_f4.dsl[job.pipeline];
        if (vkAllocateDescriptorSets(g_f4.dev,&ai,sets+j)!=VK_SUCCESS) return false;
        for (unsigned h=0;h<job.count;h++) {
            const HxDescriptor &d=hx_descriptors_table[job.first+h];
            VkWriteDescriptorSet w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet=sets[j]; w.dstBinding=d.slot; w.dstArrayElement=d.element;
            w.descriptorType=VkDescriptorType(d.type); w.descriptorCount=1;
            VkDescriptorBufferInfo bi={};
            VkDescriptorImageInfo ii={};
            if (d.type==6 || d.type==7) {
                bi.buffer=d.resource==1?g_f4.ubo[slot]:hx_live.buffers[d.resource];
                if (!bi.buffer) return false;
                bi.offset=d.offset; bi.range=d.bytes; w.pBufferInfo=&bi;
            } else {
                ii.imageLayout=VK_IMAGE_LAYOUT_GENERAL;
                if (d.type==0) ii.sampler=d.resource?g_f4.samp:hx_live.nearest;
                else {
                    ii.imageView=d.resource>=512?g_f4.dview[d.resource-512]:hx_live.views[d.resource];
                    if (!ii.imageView) return false;
                }
                w.pImageInfo=&ii;
            }
            vkUpdateDescriptorSets(g_f4.dev,1,&w,0,nullptr);
        }
    }
    return true;
}

static int hx_record_slot(VkCommandBuffer cmd,uint64_t seq,f4_slot &s)
{
    const unsigned i=seq%F4_RING;
    const uint64_t n=seq-hx_live.origin;
    s.hx_phase=n==0?0:(n&1)?1:2;
    const HxPlan &p=hx_plans[s.hx_phase];
    const auto *sets=n?hx_live.sets[i]:hx_live.initial;
    for (unsigned j=0;j<p.count;j++) {
        const auto &job=hx_dispatches[p.start+j];
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,g_f4.pipe[job.pipeline]);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,g_f4.pl[job.pipeline],0,1,&sets[j],0,nullptr);
        vkCmdDispatch(cmd,job.x,job.y,job.z);
    }
    return int(p.count);
}
