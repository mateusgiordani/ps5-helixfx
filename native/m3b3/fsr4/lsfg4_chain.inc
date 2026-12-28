// SPDX-License-Identifier: GPL-3.0-or-late
// ps5vk inline compute only. The driver snapshots descriptors at dispatch
// and by default drains after each one. Select only level ends on export.


// The canonical module links a prebuilt ps5vk. Select drains at inline
// export, before timestamps are inserted. Never change device flags or the
// original recording. Keep each selected driver's fence value and poll mode.
template<unsigned Max>
struct ps5vk_inline_barriers {
    VkCommandBuffer owner;
    uint64_t sequence;
    unsigned scanOffset, count, barriers;
    bool pending, automatic, keep[Max];

    void begin(VkCommandBuffer cmd, uint64_t seq, unsigned before) {
        owner = cmd;
        sequence = seq;
        scanOffset = before;
        pending = automatic = true;
        count = barriers = 0;
    }
    void ps5vk_ps5_set_dispatch_barrier(VkCommandBuffer cmd, int enable) {
        if (cmd == owner) automatic = enable != 0;
    }
    void ps5vk_ps5_emit_compute_barrier(VkCommandBuffer cmd) {
        if (cmd == owner && count && !keep[count-1]) {
            keep[count-1] = true;
            ++barriers;
        }
    }
    void dispatch(VkCommandBuffer cmd) {
        keep[count++] = false;
        if (automatic) ps5vk_ps5_emit_compute_barrier(cmd);
    }

    // Validate every dispatch even when batching is disabled. Zero refuses
    // export without moving packets or changing timestamp positions.
    unsigned compact(uint32_t *buf, unsigned n, uint64_t seq, uint32_t *marks, unsigned markCount) {
        if (sequence != seq || !count || count > Max || !keep[count-1] ||
            n < 9+16 || scanOffset > n-9-16 || buf[0] != 0xc0079300u) return 0;
        unsigned ends[Max];
        unsigned at = 9+scanOffset;
        for (unsigned i=0; i<count; ++i) {
            const unsigned end = n-16;
            while (at < end && (buf[at] & 0xc000ffffu) == 0xc0007600u) {
                unsigned size = 2+((buf[at] >> 16) & 0x3fff);
                if (size > end-at) return 0;
                at += size;
            }
            if (end-at < 24 || buf[at] != 0xc0031500u || buf[at+5] != 0xc0004600u ||
                buf[at+6] != 0x407u || !f4_is_barrier(buf+at+7)) return 0;
            at += 24;
            ends[i] = at;
        }
        // No compaction prefix in nobatch mode, even after a post pass.
        const unsigned prefix = barriers == count ? 0u : scanOffset;
        if (barriers == count) return n;
        unsigned src = 9+prefix, dst = src;
        for (unsigned i=0; i<count; ++i) {
            const unsigned length = ends[i]-src-(keep[i] ? 0 : 19);
            if (dst != src) memmove(buf+dst,buf+src,length*sizeof(*buf));
            dst += length;
            src = ends[i];
        }
        for (unsigned j=0; j<markCount; ++j) {
            unsigned removed = 0;
            for (unsigned i=0; i<count && ends[i]-9 <= marks[j]; ++i)
                if (!keep[i]) removed += 19;
            marks[j] -= removed;
        }
        memmove(buf+dst,buf+src,(n-src)*sizeof(*buf));
        return dst+n-src;
    }
};

namespace lsfg::v2 {
struct Chain {
    struct Params {
        uint32_t x, y, colour, hdr;
        float inverse, phase;
        uint32_t padding[2];
    };
    static_assert(sizeof(Params) == 32);
    struct Kernel {
        VkDescriptorSetLayout set;
        VkPipelineLayout layout;
        VkPipeline pipeline;
    } kernels[33]{};
    struct Step {
        Pass pass;
        VkDescriptorSet set;
    };
    VkDevice dev{};
    VmaAllocator va{};
    VkBuffer arena{};
    VmaAllocation allocation{};
    VkDescriptorPool pool{};
    VkSampler sampler[3]{};
    VkImage images[maxImages]{};
    VkImageView views[maxImages]{};
    Plan plan{};
    Graph graph{};
    Step *steps{};
    uint8_t *mapped{};
    uint32_t arenaBytes{}, owned{}, state{}, frames{};
    bool wasHdr{};
    static constexpr unsigned maxDispatches = 333;
    ps5vk_inline_barriers<maxDispatches> drains{};
    bool noBatch{};
    static constexpr unsigned stride = 256;
    uint32_t uniformOffset(unsigned slot) const { return graph.heap + stride*(1+slot); }

    void destroy()
    {
        if (pool) vkDestroyDescriptorPool(dev, pool, nullptr);
        for (auto &k : kernels) {
            if (k.pipeline) vkDestroyPipeline(dev, k.pipeline, nullptr);
            if (k.layout) vkDestroyPipelineLayout(dev, k.layout, nullptr);
            if (k.set) vkDestroyDescriptorSetLayout(dev, k.set, nullptr);
        }
        for (auto s : sampler) if (s) vkDestroySampler(dev, s, nullptr);
        for (unsigned i=0; i<graph.images; ++i) if (images[i]) {
            if (views[i]) vkDestroyImageView(dev, views[i], nullptr);
            vkDestroyImage(dev, images[i], nullptr);
        }
        if (arena) vmaDestroyBuffer(va, arena, allocation);
        free(steps);
        steps = nullptr;
        // The owner deletes this object immediately after destroy().
    }

    bool resources(VmaPool block, uint64_t limit, const Image *ims, VkImageView newer,
                   VkImageView older, VkImageView added)
    {
        if (!block || !newer || !older || !added ||
            uint64_t(graph.heap)+stride*(1+F4_RING) > limit) return false;
        arenaBytes = uniformOffset(F4_RING);
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = arenaBytes;
        bi.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
        VmaAllocationCreateInfo ac{};
        ac.pool = block;
        ac.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT;
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(va, &bi, &ac, &arena, &allocation, &info) != VK_SUCCESS ||
            !info.pMappedData || info.size < arenaBytes) return false;
        mapped = static_cast<uint8_t *>(info.pMappedData);
        for (unsigned i=0; i<graph.images; ++i) {
            const auto im = ims[i];
            const bool dummy = im.role == Scratch;
            if (im.role && !dummy) {
                views[i] = im.role == Newer ? newer : im.role == Older ? older : added;
                continue;
            }
            // ps5vk_image.c:791-801,1109-1117: OPTIMAL without an
            // attachment usage is row-linear. ALIAS_BIT is refused.
            VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ci.imageType = VK_IMAGE_TYPE_2D;
            ci.format = im.format == RGBA8 ? VK_FORMAT_R8G8B8A8_UNORM :
                        im.format == RG16F ? VK_FORMAT_R16G16_SFLOAT : VK_FORMAT_R16_SFLOAT;
            ci.extent = {dummy ? 1u : im.width, dummy ? 1u : im.height, 1};
            ci.mipLevels = ci.arrayLayers = 1;
            ci.samples = VK_SAMPLE_COUNT_1_BIT;
            ci.tiling = VK_IMAGE_TILING_OPTIMAL;
            ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
            if (vkCreateImage(dev, &ci, nullptr, &images[i]) != VK_SUCCESS) return false;
            VkMemoryRequirements req{};
            vkGetImageMemoryRequirements(dev, images[i], &req);
            const auto offset = info.offset + (dummy ? graph.heap : plan.offsets[i]);
            if (req.size != (dummy ? stride : plan.sizes[i]) || !req.alignment ||
                offset % req.alignment || !(req.memoryTypeBits & (1u << info.memoryType)) ||
                vkBindImageMemory(dev, images[i], info.deviceMemory, offset) != VK_SUCCESS) return false;
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = images[i];
            vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
            vi.format = ci.format;
            vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
            if (vkCreateImageView(dev, &vi, nullptr, &views[i]) != VK_SUCCESS) return false;
            ++owned;
        }
        for (unsigned i=0; i<3; ++i) {
            VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            // GRPH 1 = linear zero border, 2 = linear clamp. Nearest is reserved.
            si.magFilter = si.minFilter = i ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
            si.addressModeU = si.addressModeV = si.addressModeW =
                i == 1 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            if (vkCreateSampler(dev, &si, nullptr, &sampler[i]) != VK_SUCCESS) return false;
        }
        return true;
    }

    bool descriptors(const uint8_t *passes, const uint8_t *binds)
    {
        VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,0}};
        steps = static_cast<Step *>(calloc(graph.passes, sizeof(Step)));
        if (!steps) return false;
        unsigned counts[2]{};
        for (unsigned t=0; t<graph.passes; ++t) {
            auto p = steps[t].pass = v2::record<Pass>(passes,t);
            if (++counts[p.list/2] > maxDispatches) return false;
            for (unsigned j=0; j<p.count; ++j)
                ++sizes[v2::record<Bind>(binds,p.first+j).kind].descriptorCount;
        }
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pc.maxSets = graph.passes;
        pc.poolSizeCount = 3;
        pc.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(dev,&pc,nullptr,&pool) != VK_SUCCESS) return false;
        for (unsigned t=0; t<graph.passes; ++t) {
            auto &step = steps[t];
            const auto p = step.pass;
            auto &k = kernels[p.row];
            VkDescriptorSetLayoutBinding slots[maxBinds]{};
            VkWriteDescriptorSet writes[maxBinds]{};
            VkDescriptorImageInfo ii[maxBinds]{};
            const unsigned base = p.row == 0 || p.row == 3 ? 0 : 1;
            unsigned n = 0;
            for (unsigned j=0; j<p.count; ++j) {
                auto b = v2::record<Bind>(binds,p.first+j);
                slots[j] = {base+j,sizes[b.kind].type,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
                if (!b.kind) continue;
                ii[j] = {b.kind == 1 ? sampler[b.sampler] : VK_NULL_HANDLE,views[b.image],VK_IMAGE_LAYOUT_GENERAL};
                auto &w = writes[n++];
                w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                w.dstBinding = base+j;
                w.descriptorCount = 1;
                w.descriptorType = slots[j].descriptorType;
                w.pImageInfo = &ii[j];
            }
            if (!k.set) {
                VkDescriptorSetLayoutCreateInfo dc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
                dc.bindingCount = p.count;
                dc.pBindings = slots;
                if (vkCreateDescriptorSetLayout(dev,&dc,nullptr,&k.set) != VK_SUCCESS) return false;
                VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
                lc.setLayoutCount = 1;
                lc.pSetLayouts = &k.set;
                if (vkCreatePipelineLayout(dev,&lc,nullptr,&k.layout) != VK_SUCCESS) return false;
            }
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool = pool;
            ai.descriptorSetCount = 1;
            ai.pSetLayouts = &k.set;
            if (vkAllocateDescriptorSets(dev,&ai,&step.set) != VK_SUCCESS) return false;
            for (unsigned j=0; j<n; ++j) writes[j].dstSet = step.set;
            vkUpdateDescriptorSets(dev,n,writes,0,nullptr);
        }
        return true;
    }

    bool attach(ShaderPackV2 &pack, unsigned profile, VkDevice device, VmaAllocator allocator,
                VmaPool block, uint64_t limit, VkImageView newer, VkImageView older, VkImageView added)
    {
        dev = device;
        va = allocator;
        uint8_t *data = nullptr;
        auto planner = static_cast<Planner *>(calloc(1,sizeof(Planner)));
        if (!planner || profile >= 3 || !pack.graph(profile,plan,&data,planner)) {
            free(planner);
            return false;
        }
        graph = v2::record<Graph>(data);
        auto ims = data+sizeof(Graph);
        auto passes = ims+graph.images*sizeof(Image);
        auto binds = passes+graph.passes*sizeof(Pass);
        const bool ok = planner->schedule(graph,plan,reinterpret_cast<Pass *>(passes),reinterpret_cast<Bind *>(binds)) &&
            resources(block,limit,planner->scheduledImages(),newer,older,added) && descriptors(passes,binds);
        free(planner);
        free(data);
        if (!ok) return false;
        return pack.stream([&](uint32_t id, uint32_t flags, const uint32_t *code, size_t words, const char *entry) {
            const unsigned row = flags & 2 ? 32 : id-401;
            auto &k = kernels[row];
            const auto layout = kernels[row == 32 ? 3 : row].layout;
            if (!layout || lsfg_f4t_compile_check()) return false;
            VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            sm.codeSize = words*4;
            sm.pCode = code;
            VkShaderModule module{};
            if (vkCreateShaderModule(dev,&sm,nullptr,&module) != VK_SUCCESS) return false;
            VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            ci.layout = layout;
            ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            ci.stage.module = module;
            ci.stage.pName = entry;
            const auto result = vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&k.pipeline);
            vkDestroyShaderModule(dev,module,nullptr);
            return result == VK_SUCCESS;
        });
    }

    template<class Mark>
    bool record(VkCommandBuffer cmd, uint64_t seq, float phase, bool hdr, bool reset, bool skip, Mark mark, unsigned prefix = 0)
    {
        if (reset || !frames || hdr != wasHdr) {
            wasHdr = hdr;
            // Caller waits for the previous use before touching shared history.
            // CmdClearColorImage on linear images needs queue submission.
            memset(mapped,0,plan.persistent);
            ps5vk_flush_cpu_cache(mapped,plan.persistent);
            state = frames = 0;
        }
        ++frames;
        const bool generate = frames > 2 && !skip;
        const auto off = uniformOffset(seq % F4_RING);
        const Params params{0,0,0,uint32_t(hdr),65536.f/graph.scale,phase,{}};
        memcpy(mapped+off,&params,sizeof params);
        ps5vk_flush_cpu_cache(mapped+off,sizeof params);
        drains.begin(cmd,seq,prefix);
        struct Restore {
            decltype(drains) &control;
            VkCommandBuffer cmd;
            ~Restore() { control.ps5vk_ps5_set_dispatch_barrier(cmd,1); }
        } restore{drains,cmd};
        if (!noBatch) drains.ps5vk_ps5_set_dispatch_barrier(cmd,0);
        VkDescriptorBufferInfo ub{arena,off,sizeof params};
        for (unsigned t=0; t<graph.passes; ++t) {
            const auto &step = steps[t];
            const auto p = step.pass;
            if (p.list/2 != state) continue;
            if (p.list & 1) {
                mark(generate);
                if (!generate) break;
            }
            if (p.row == 0 || p.row == 3) {
                VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w.dstSet = step.set;
                w.descriptorCount = 1;
                w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                w.pBufferInfo = &ub;
                vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
            }
            auto layout = kernels[p.row].layout;
            auto pipe = kernels[hdr && p.row == 3 ? 32 : p.row].pipeline;
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&step.set,0,nullptr);
            vkCmdDispatch(cmd,p.x,p.y,1);
            drains.dispatch(cmd);
            if (t+1 == graph.passes || steps[t+1].pass.list != p.list ||
                steps[t+1].pass.level != p.level)
                drains.ps5vk_ps5_emit_compute_barrier(cmd);
        }
        state ^= 1;
        return generate;
    }
};
} // namespace lsfg::v2
