// SPDX-License-Identifier: GPL-3.0-only
// Run the actual packed-byte PASS 9 variant on Mesa lavapipe. Linear,
// coherent images make the synthetic fixture and output directly visible.
#include <vulkan/vulkan.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "../mvfg_spv_f4i.h"
#include "../f4w_guard.h"
#define OK(expr) assert((expr) == VK_SUCCESS)
constexpr unsigned W = 3840, H = 2160, N = W * H;
int main()
{
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo = &app;
    VkInstance instance;
    OK(vkCreateInstance(&ic, nullptr, &instance));
    uint32_t n = 1;
    VkPhysicalDevice phys;
    OK(vkEnumeratePhysicalDevices(instance, &n, &phys));
    float priority = 1;
    VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qc.queueCount = 1;
    qc.pQueuePriorities = &priority;
    VkPhysicalDeviceFeatures features{};
    features.shaderStorageImageExtendedFormats = true;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.pEnabledFeatures = &features;
    dc.queueCreateInfoCount = 1;
    dc.pQueueCreateInfos = &qc;
    VkDevice d;
    OK(vkCreateDevice(phys, &dc, nullptr, &d));
    VkQueue queue;
    vkGetDeviceQueue(d, 0, 0, &queue);
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(phys, &mem);
    VkDeviceMemory alloc[7];
    uint32_t *ptr[7];
    auto storage = [&](unsigned i, VkMemoryRequirements req)
    {
        uint32_t j = 0;
        while (j < mem.memoryTypeCount &&
               (!(req.memoryTypeBits & (1u << j)) || (mem.memoryTypes[j].propertyFlags & 6) != 6))
            ++j;
        assert(j < mem.memoryTypeCount);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.memoryTypeIndex = j;
        a.allocationSize = req.size;
        OK(vkAllocateMemory(d, &a, nullptr, &alloc[i]));
        void *p;
        OK(vkMapMemory(d, alloc[i], 0, VK_WHOLE_SIZE, 0, &p));
        memset(p, 0, req.size);
        ptr[i] = (uint32_t *)p;
    };
    VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sc.minFilter = sc.magFilter = VK_FILTER_LINEAR;
    sc.addressModeU = sc.addressModeV = sc.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler sampler;
    OK(vkCreateSampler(d, &sc, nullptr, &sampler));
    VkImage img[3];
    VkImageView view[3];
    for (unsigned i = 0; i < 3; i++)
    {
        VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        c.format = VK_FORMAT_R8G8B8A8_UNORM;
        c.imageType = VK_IMAGE_TYPE_2D;
        c.extent = {W, H, 1};
        c.mipLevels = c.arrayLayers = 1;
        c.samples = VK_SAMPLE_COUNT_1_BIT;
        c.tiling = VK_IMAGE_TILING_LINEAR;
        c.initialLayout = VK_IMAGE_LAYOUT_PREINITIALIZED;
        c.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
        OK(vkCreateImage(d, &c, nullptr, &img[i]));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(d, img[i], &req);
        storage(i, req);
        OK(vkBindImageMemory(d, img[i], alloc[i], 0));
        VkImageSubresource sub{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0};
        VkSubresourceLayout layout;
        vkGetImageSubresourceLayout(d, img[i], &sub, &layout);
        assert(layout.rowPitch == 4 * W && !layout.offset);
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = img[i];
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = c.format;
        v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        OK(vkCreateImageView(d, &v, nullptr, &view[i]));
    }
    VkBuffer buf[4];
    const uint64_t sizes[] = {F4WG_KEYS, F4WG_SNAP, 1024, F4WG_UI};
    for (unsigned i = 0; i < 4; i++)
    {
        VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        c.size = sizes[i];
        c.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        OK(vkCreateBuffer(d, &c, nullptr, &buf[i]));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(d, buf[i], &req);
        storage(i + 3, req);
        OK(vkBindBufferMemory(d, buf[i], alloc[i + 3], 0));
    }
    constexpr auto CS = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, ST = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                   SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    VkDescriptorPoolSize sizeset[] = {{CS, 2}, {ST, 2}, {SB, 4}};
    VkDescriptorPoolCreateInfo poolinfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolinfo.maxSets = 1;
    poolinfo.poolSizeCount = 3;
    poolinfo.pPoolSizes = sizeset;
    VkDescriptorPool pool;
    OK(vkCreateDescriptorPool(d, &poolinfo, nullptr, &pool));
    VkDescriptorSetLayoutBinding bindings[8];
    for (unsigned i = 0; i < 8; i++)
        bindings[i] = {i, i < 2 ? CS : i == 2 || i == 6 ? ST : SB, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lc.bindingCount = 8;
    lc.pBindings = bindings;
    VkDescriptorSetLayout sl;
    OK(vkCreateDescriptorSetLayout(d, &lc, nullptr, &sl));
    VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    sa.descriptorPool = pool;
    sa.descriptorSetCount = 1;
    sa.pSetLayouts = &sl;
    VkDescriptorSet set;
    OK(vkAllocateDescriptorSets(d, &sa, &set));
    for (unsigned i = 0; i < 8; i++)
    {
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = set;
        w.dstBinding = i;
        w.descriptorType = bindings[i].descriptorType;
        w.descriptorCount = 1;
        VkDescriptorImageInfo im{sampler, view[std::min(i, 2u)], VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorBufferInfo bi{};
        if (w.descriptorType == SB)
        {
            unsigned j = i == 7 ? 3 : i - 3;
            bi = {buf[j], 0, sizes[j]};
            w.pBufferInfo = &bi;
        }
        else
            w.pImageInfo = &im;
        vkUpdateDescriptorSets(d, 1, &w, 0, nullptr);
    }
    struct Push
    {
        unsigned seq, ntimes;
        float t0, t1, t;
        unsigned stage, hud, age, rw, rh;
        float scale, vib, con;
    };
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &sl;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VkPipelineLayout layout;
    OK(vkCreatePipelineLayout(d, &pl, nullptr, &layout));
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    sm.codeSize = sizeof(g_mvfg_spv14);
    sm.pCode = g_mvfg_spv14;
    VkShaderModule module;
    OK(vkCreateShaderModule(d, &sm, nullptr, &module));
    VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cp.layout = layout;
    cp.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                nullptr,
                0,
                VK_SHADER_STAGE_COMPUTE_BIT,
                module,
                "main",
                nullptr};
    VkPipeline pipe;
    OK(vkCreateComputePipelines(d, VK_NULL_HANDLE, 1, &cp, nullptr, &pipe));
    VkCommandPoolCreateInfo poolc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    poolc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkCommandPool cmds;
    OK(vkCreateCommandPool(d, &poolc, nullptr, &cmds));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = cmds;
    ca.commandBufferCount = 1;
    VkCommandBuffer cmd;
    OK(vkAllocateCommandBuffers(d, &ca, &cmd));
    auto A = ptr[0], B = ptr[1], out = ptr[2], snap = ptr[4], tags = ptr[5], ui = ptr[6];
    constexpr unsigned actor = W * 1200 + 1920, head = W * 790 + 1920, phone = W * 1800 + 3300, edge = actor + 10,
                       compass = W * 100 + 1800;
    constexpr unsigned warped = 0x8500ff00, real = 0x00332211;
    std::fill_n(A, N, real);
    std::fill_n(B, N, real);
    tags[0] = 6;
    tags[2] = 5;
    tags[16] = 6;
    tags[18] = 5;
    tags[3] = 6 << 5;
    tags[7] = (16 << 16) | 40;
    auto mask = [&](unsigned f, unsigned p, bool full)
    {
        for (unsigned k = 0; k <= (unsigned)full; k++)
            ui[(2 * (f % 3) + k) * (N / 32) + p / 32] |= 1u << (p % 32);
    };
    for (unsigned f : {5, 6})
    {
        mask(f, phone, true);
        mask(f, compass, true);
        mask(f, edge, false);
        mask(f, phone + 2, false);
        mask(f, actor + 20, true);
        for (unsigned y = 400; y < 800; y++)
            for (unsigned x = 930; x < 990; x++)
                snap[2 * ((f % 3) * F4WG_N + y * 1920 + x) + 1] = 0x3f800000;
    }
    bool first = true;
    auto run = [&](unsigned flags, unsigned age = 3)
    {
        std::fill_n(out, N, warped);
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        OK(vkBeginCommandBuffer(cmd, &begin));
        for (auto image : img)
        {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.image = image;
            b.oldLayout = first ? VK_IMAGE_LAYOUT_PREINITIALIZED : VK_IMAGE_LAYOUT_GENERAL;
            b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                                 0, nullptr, 1, &b);
        }
        first = false;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &set, 0, nullptr);
        for (unsigned stage : f4wg_stages)
        {
            Push p{6, 1, .5f, 0, .5f, stage, flags | 4096u, age, 1920, 1080, 2};
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(p), &p);
            vkCmdDispatch(cmd,
                          stage == 0   ? 1
                          : stage == 4 ? 240
                          : stage == 3 ? 240
                                       : 30,
                          stage == 0   ? 1
                          : stage == 4 ? 135
                          : stage == 3 ? 135
                                       : 17,
                          1);
            VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &b, 0,
                                 nullptr, 0, nullptr);
        }
        OK(vkEndCommandBuffer(cmd));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        OK(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
        OK(vkQueueWaitIdle(queue));
    };
    A[actor + 20] = 0x00664499; // moving marker, no matching static box
    A[phone] = 0x00110055; // voted phone with changed text
    run(0);
    assert(out[phone] == (0x85000000 | real) && out[compass] == out[phone] && out[actor] == out[phone]);
    assert(out[edge] == warped && out[head] == warped && out[0] == warped && out[phone + 1] == warped);
    assert(out[actor + 20] == warped && out[phone + 2] == warped);
    run(16384);
    assert(out[head] == (0x85000000 | real) && out[edge] == warped);
    run(2 | 2048);
    assert(out[phone] == (0x80000000 | real) && out[edge] == warped);
    tags[16] = 3;
    tags[18] = 2;
    mask(3, actor, true);
    run(0);
    assert(out[actor] == warped && out[phone] == warped);
    A[phone + 3] = B[phone + 3] = 0xff112233; // SDR alpha fallback with current votes
    run(0, 1);
    assert(out[phone + 3] == 0x85112233);
    assert(out[actor] != warped);
    tags[224] = 144;
    run(0);
    assert(out[actor] == warped);
    tags[224] = 0;
    tags[2] = 4;
    run(0);
    assert(out[actor] == warped && out[phone] == warped);
    vkDestroyCommandPool(d, cmds, nullptr);
    vkDestroyPipeline(d, pipe, nullptr);
    vkDestroyShaderModule(d, module, nullptr);
    vkDestroyPipelineLayout(d, layout, nullptr);
    vkDestroyDescriptorPool(d, pool, nullptr);
    vkDestroyDescriptorSetLayout(d, sl, nullptr);
    vkDestroySampler(d, sampler, nullptr);
    for (auto b : buf)
        vkDestroyBuffer(d, b, nullptr);
    for (auto v : view)
        vkDestroyImageView(d, v, nullptr);
    for (auto i : img)
        vkDestroyImage(d, i, nullptr);
    for (auto a : alloc)
    {
        vkUnmapMemory(d, a);
        vkFreeMemory(d, a, nullptr);
    }
    vkDestroyDevice(d, nullptr);
    vkDestroyInstance(instance, nullptr);
    puts("Vulkan PASS 9: SDR/HDR phone, compass, alpha, actor, head, UI veto, age and stale tags passed");
}
