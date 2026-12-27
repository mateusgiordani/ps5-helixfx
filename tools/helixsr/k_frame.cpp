// The whole Preset K frame (720p to the recorded output size, HDR, inverted depth, low-resolution motion, automatic exposure) in plain Vulkan:
// own images, history, arena and barriers, no D3D12. Local test program, needs the private files of k_frame_prep.py.
// k_frame [frames] [subgroup] : prints "scene frame CRC32C" like the timing kit and the GPU time.
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <nmmintrin.h>
#include "scene.h"
using U = unsigned long long;
#include "k_plan.h"
// hx_k_plan without its fixed 4K grid check: the grid now comes from the recording of each output size.
static bool k_ranges(unsigned stage, const KWindow windows[2], uint64_t allocation, const KRange ranges[8], KPayload* result) {
    const auto w = windows[stage >= 11 && stage < 24];
    if (w.start % 256 || w.start >= w.end || w.end > allocation || w.end - w.start > (1ull << 27)) return false;
    KPayload out{};
    for (unsigned i = 0; i < 8; i++) {
        const auto r = ranges[i];
        if (!r.bytes) { if (r.offset) return false; continue; }
        if (r.offset % 4 || r.offset < w.start || r.offset >= w.end || r.bytes > w.end - r.offset) return false;
        out.offsets[i] = r.offset - w.start; out.lengths[i] = (uint32_t)r.bytes;
    }
    if (!out.lengths[0] || !out.lengths[1] || !out.lengths[2]) return false;
    *result = out; return true;
}
#include "ktable.h"
#define REQUIRE(x) do { auto r_ = (x); if (!r_) { fprintf(stderr, "STOP line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define VK(x) do { VkResult r_ = (x); if (r_) { fprintf(stderr, "STOP line %d: %s = %d\n", __LINE__, #x, r_); exit(1); } } while (0)

#pragma pack(push, 1)
struct Span { U off; unsigned n; };
struct Frame { unsigned expo, inlo[8], out[11]; unsigned char ubo[5][288], par[3328]; };   // ubo: sum, reduce, copy, input, history copy
struct Layout {      // written by k_frame_prep.py from the recording: everything that depends on the output size
    char magic[4]; unsigned ow, oh, w84, h84, w86, h86, expo, in_x, in_y; U win[4]; struct { U offset, size; } role[14];
    unsigned grid[8][28][2], shift[3][8][3];       // grid by frames since reset % 8 and stage; window shift x, y, width
};
#pragma pack(pop)

static VkPhysicalDevice ph; static VkDevice dev; static VkQueue queue; static unsigned family;
static VkPhysicalDeviceMemoryProperties mem;
static std::vector<char> load(const std::string& n) {
    FILE* f = fopen(n.c_str(), "rb"); if (!f) { fprintf(stderr, "no file %s\n", n.c_str()); exit(1); }
    std::vector<char> v; char b[65536]; size_t k; while ((k = fread(b, 1, sizeof(b), f))) v.insert(v.end(), b, b + k); fclose(f); return v;
}
static VkDeviceMemory grab(VkMemoryRequirements q, unsigned want) {
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; a.allocationSize = q.size;
    for (; a.memoryTypeIndex < mem.memoryTypeCount; a.memoryTypeIndex++)
        if ((q.memoryTypeBits >> a.memoryTypeIndex & 1) && (mem.memoryTypes[a.memoryTypeIndex].propertyFlags & want) == want) break;
    REQUIRE(a.memoryTypeIndex < mem.memoryTypeCount);
    VkDeviceMemory m; VK(vkAllocateMemory(dev, &a, nullptr, &m)); return m;
}
struct Buf { VkBuffer b; char* p; U n; };
static Buf buffer(U n, unsigned usage, unsigned want) {
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; ci.size = n; ci.usage = usage;
    Buf r{nullptr, nullptr, n}; VK(vkCreateBuffer(dev, &ci, nullptr, &r.b));
    VkMemoryRequirements q; vkGetBufferMemoryRequirements(dev, r.b, &q); auto m = grab(q, want); VK(vkBindBufferMemory(dev, r.b, m, 0));
    if (want & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) VK(vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, (void**)&r.p));
    return r;
}
struct Img { VkImage i; VkImageView v; unsigned w, h; };
static Img image(VkFormat f, unsigned w, unsigned h) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = f; ci.extent = {w, h, 1}; ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Img r{nullptr, nullptr, w, h}; VK(vkCreateImage(dev, &ci, nullptr, &r.i));
    VkMemoryRequirements q; vkGetImageMemoryRequirements(dev, r.i, &q); VK(vkBindImageMemory(dev, r.i, grab(q, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = r.i; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = f; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VK(vkCreateImageView(dev, &vi, nullptr, &r.v)); return r;
}
struct Pipe { VkPipeline p; VkPipelineLayout l; VkDescriptorSetLayout d; std::map<unsigned, VkDescriptorType> b; std::string name; };
static VkSampler point, linear;
static unsigned forced;
// Every resource of every shader sits in set 0. The binding types come from the module.
static Pipe pipe(const std::string& file, const std::map<unsigned, std::vector<VkSampler>>& samplers) {
    auto raw = load(file); std::vector<unsigned> w(raw.size() / 4); memcpy(w.data(), raw.data(), raw.size());
    std::map<unsigned, unsigned> bind, kind, image, elem, count, value; std::vector<std::array<unsigned, 3>> ptr, var;
    bool push = false;
    for (size_t i = 5; i < w.size(); i += w[i] >> 16) {
        const unsigned op = w[i] & 65535; const unsigned* x = &w[i + 1];
        if (op == 71 && x[1] == 33) bind[x[0]] = x[2];
        if (op == 71 && x[1] == 34) REQUIRE(x[2] == 0);
        if (op == 25) image[x[0]] = x[6];
        if (op == 26) kind[x[0]] = 26;
        if (op == 28) { elem[x[0]] = x[1]; count[x[0]] = x[2]; }
        if (op == 43) value[x[1]] = x[2];
        if (op == 32) ptr.push_back({x[0], x[1], x[2]});
        if (op == 59) { var.push_back({x[0], x[1], x[2]}); push |= x[2] == 9; }
    }
    Pipe r; r.name = file;
    std::vector<VkDescriptorSetLayoutBinding> bb;
    for (auto& v : var) if (bind.count(v[1])) {
        unsigned t = 0; for (auto& p : ptr) if (p[0] == v[0]) t = p[2];
        VkDescriptorSetLayoutBinding b{bind[v[1]], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        if (v[2] == 2) b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        if (v[2] == 0) {
            if (elem.count(t)) { b.descriptorCount = value[count[t]]; t = elem[t]; }
            if (image.count(t)) b.descriptorType = image[t] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            else {
                REQUIRE(kind.count(t)); b.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
                REQUIRE(samplers.count(b.binding) && samplers.at(b.binding).size() == b.descriptorCount); b.pImmutableSamplers = samplers.at(b.binding).data();
            }
        }
        if (b.descriptorType != VK_DESCRIPTOR_TYPE_SAMPLER) r.b[b.binding] = b.descriptorType;
        bb.push_back(b);
    }
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; dl.bindingCount = bb.size(); dl.pBindings = bb.data();
    VK(vkCreateDescriptorSetLayout(dev, &dl, nullptr, &r.d));
    VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 96};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; pl.setLayoutCount = 1; pl.pSetLayouts = &r.d; pl.pushConstantRangeCount = push; pl.pPushConstantRanges = &pr;
    VK(vkCreatePipelineLayout(dev, &pl, nullptr, &r.l));
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; mi.codeSize = raw.size(); mi.pCode = w.data();
    VkShaderModule m; VK(vkCreateShaderModule(dev, &mi, nullptr, &m));
    VkPipelineShaderStageRequiredSubgroupSizeCreateInfo rq{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO}; rq.requiredSubgroupSize = forced;
    if (auto w = getenv("K_WAVE32")) for (; *w; w++) if (file.find(*w == 'i' ? "input" : *w == 'r' ? "reduce" : *w == 's' ? "expo_sum" : *w == 'o' ? "SPV_OUT" : "SPV_") != std::string::npos) rq.requiredSubgroupSize = 32;   // these stay at 32
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, &rq, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, "main", nullptr}; ci.layout = r.l;
    VK(vkCreateComputePipelines(dev, nullptr, 1, &ci, nullptr, &r.p)); vkDestroyShaderModule(dev, m, nullptr); return r;
}
static VkCommandBuffer cb; static VkDescriptorPool pool;
static void barrier() {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
}
struct Arg { VkBuffer b; U off, n; VkImageView v; };
static VkDescriptorSet descriptors(const Pipe& p, const std::map<unsigned, Arg>& a) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 1, &p.d};
    VkDescriptorSet s; VK(vkAllocateDescriptorSets(dev, &ai, &s));
    for (auto& [b, t] : p.b) {
        if (!a.count(b)) { if (b >= 120) continue; fprintf(stderr, "%s: binding %u type %d has no resource\n", p.name.c_str(), b, t); exit(1); }
        auto& x = a.at(b); VkDescriptorBufferInfo bi{x.b, x.off, x.n}; VkDescriptorImageInfo ii{nullptr, x.v, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, b, 0, 1, t, x.v ? &ii : nullptr, x.v ? nullptr : &bi, nullptr};
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }
    return s;
}
static void run(const Pipe& p, VkDescriptorSet s, const void* push, unsigned x, unsigned y) {
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p.p);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p.l, 0, 1, &s, 0, nullptr);
    if (push) vkCmdPushConstants(cb, p.l, VK_SHADER_STAGE_COMPUTE_BIT, 0, 96, push);
    vkCmdDispatch(cb, x, y, 1); barrier();
}
int main(int argc, char** argv) {
    const unsigned limit = argc > 1 ? atoi(argv[1]) : 480; forced = argc > 2 ? atoi(argv[2]) : 32;
    const bool swap = getenv("K_SWAP_SAMPLERS"), rules = getenv("K_RULES");
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ici.pApplicationInfo = &app;
    VkInstance inst; VK(vkCreateInstance(&ici, nullptr, &inst)); unsigned n = 1; vkEnumeratePhysicalDevices(inst, &n, &ph); REQUIRE(n == 1);
    vkGetPhysicalDeviceMemoryProperties(ph, &mem); VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(ph, &props);
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
    VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12};
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11}; vkGetPhysicalDeviceFeatures2(ph, &f2); f2.features.robustBufferAccess = 0; f13.robustImageAccess = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(ph, &n, nullptr); std::vector<VkQueueFamilyProperties> qs(n); vkGetPhysicalDeviceQueueFamilyProperties(ph, &n, qs.data());
    for (family = 0; family < n; family++) if ((qs[family].queueFlags & 3) == 3) break; REQUIRE(family < n);
    float one = 1; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &one};
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2}; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi;
    VK(vkCreateDevice(ph, &di, nullptr, &dev)); vkGetDeviceQueue(dev, family, 0, &queue);

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; si.maxLod = VK_LOD_CLAMP_NONE;
    VK(vkCreateSampler(dev, &si, nullptr, &point)); si.magFilter = si.minFilter = VK_FILTER_LINEAR; si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; VK(vkCreateSampler(dev, &si, nullptr, &linear));
    const std::vector<VkSampler> P{point}, L{linear}, both{swap ? linear : point, swap ? point : linear};
    const std::map<unsigned, std::vector<VkSampler>> inS{{96, P}, {97, P}, {98, P}, {101, L}, {103, L}}, outS{{0, both}}, copyS{{96, P}};
    // K_DUMPED: letters r, e, i, k take that stage from HelixSR's own shader instead of our dxc build
    const std::string dumped = getenv("K_DUMPED") ? getenv("K_DUMPED") : "";
    auto pick = [&](const char* ours, const char* theirs) { return std::string(dumped.find(theirs[5]) == std::string::npos ? ours : theirs); };
    Pipe sum = pipe("expo_sum.spv", {}), reduce = pipe(pick("mk_reduce_sum.spv", "dump_reduce.spv"), {}), expo = pipe(pick("mk_auto_exposure_copy.spv", "dump_expo.spv"), {}), input = pipe(pick("mk_input_depthinv_mvlo_hdr_v2_rel.spv", "dump_input.spv"), inS), keep = pipe(pick("mk_copy_exposure.spv", "dump_keep.spv"), copyS);
    std::vector<Pipe> net; for (int i = 0; i < 28; i++) net.push_back(pipe(steps[i].name, i == 27 ? outS : std::map<unsigned, std::vector<VkSampler>>{}));

    auto fr = load("frames.bin"); Layout lay; REQUIRE(fr.size() > sizeof(lay)); memcpy(&lay, fr.data(), sizeof(lay)); REQUIRE(!memcmp(lay.magic, "KLY1", 4));
    const char* body = fr.data() + sizeof(lay); unsigned total; memcpy(&total, body, 4); auto spans = (const Span*)(body + 4); auto frames = (const Frame*)(spans + 28 * 8);
    REQUIRE(fr.size() == sizeof(lay) + 4 + 28 * 8 * sizeof(Span) + total * sizeof(Frame)); total = std::min(total, limit);
    const KWindow windows[2] = {{lay.win[0], lay.win[1]}, {lay.win[2], lay.win[3]}}; const auto& roles = lay.role; const unsigned ow = lay.ow, oh = lay.oh;
    fprintf(stderr, "output %ux%u, arena %llu bytes, windows %llu..%llu and %llu..%llu\n", ow, oh, windows[1].end, windows[0].start, windows[0].end, windows[1].start, windows[1].end);
    const unsigned host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    const unsigned all = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    Buf arena = buffer(windows[1].end, all, local), sums = buffer(8294400, all, local), reduced = buffer(8294400, all, local);
    Buf ubo = buffer(8192, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host), staging = buffer(1280 * 720 * 16, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host);
    Buf back = buffer(U(ow) * oh * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    const VkFormat C4 = VK_FORMAT_R16G16B16A16_SFLOAT, C1 = getenv("K_R16") ? VK_FORMAT_R16_SFLOAT : VK_FORMAT_R16G16_SFLOAT;     // the console driver has no R16F storage image
    std::map<unsigned, Img> im; Img color = image(C4, 1280, 720);
    im[73] = image(VK_FORMAT_R32_SFLOAT, 1280, 720); im[74] = image(VK_FORMAT_R16G16_SFLOAT, 1280, 720); im[75] = image(C4, ow, oh);
    im[80] = image(C1, 1, 1); im[81] = image(C1, 1, 1); im[82] = image(C4, ow, oh); im[83] = image(C4, ow, oh); im[84] = image(C1, lay.w84, lay.h84); im[85] = image(C1, lay.w84, lay.h84); im[86] = image(C4, lay.w86, lay.h86);
    auto get = [&](unsigned id) { if (id >= 1 && id <= 72) return color.v; if (!im.count(id)) { fprintf(stderr, "unknown image %u\n", id); exit(1); } return im[id].v; };

    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, family}; VkCommandPool cp; VK(vkCreateCommandPool(dev, &pi, nullptr, &cp));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1}; VK(vkAllocateCommandBuffers(dev, &ca, &cb));
    VkDescriptorPoolSize ps[] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 128}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 64}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 64}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 32}, {VK_DESCRIPTOR_TYPE_SAMPLER, 32}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 64, 5, ps}; VK(vkCreateDescriptorPool(dev, &dp, nullptr, &pool));
    VkQueryPoolCreateInfo qp{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 40}; VkQueryPool query; VK(vkCreateQueryPool(dev, &qp, nullptr, &query));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence; VK(vkCreateFence(dev, &fi, nullptr, &fence));
    auto submit = [&] { VK(vkEndCommandBuffer(cb)); VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO}; s.commandBufferCount = 1; s.pCommandBuffers = &cb; VK(vkQueueSubmit(queue, 1, &s, fence)); VK(vkWaitForFences(dev, 1, &fence, 1, 10000000000ull)); VK(vkResetFences(dev, 1, &fence)); };
    const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};

    // Once: poison the arena, load tables and lookup, put every image in GENERAL with zeros.
    auto ar = load("arena.bin"); Buf up = buffer(ar.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host); memcpy(up.p, ar.data(), ar.size());
    VK(vkBeginCommandBuffer(cb, &begin)); vkCmdFillBuffer(cb, arena.b, 0, VK_WHOLE_SIZE, 0x7e007e00u); vkCmdFillBuffer(cb, sums.b, 0, VK_WHOLE_SIZE, 0x7fc00000u); vkCmdFillBuffer(cb, reduced.b, 0, VK_WHOLE_SIZE, 0x7fc00000u); barrier();
    unsigned items; memcpy(&items, up.p, 4); for (U at = 4; items--;) { Span s; memcpy(&s, up.p + at, 12); at += 12; VkBufferCopy r{at, s.off, s.n}; vkCmdCopyBuffer(cb, up.b, arena.b, 1, &r); at += s.n; }
    std::vector<VkImage> every{color.i}; for (auto& k : im) every.push_back(k.second.i);
    const VkImageSubresourceRange whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; VkClearColorValue zero{};
    for (auto i : every) { VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i, whole}; vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b); vkCmdClearColorImage(cb, i, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &whole); }
    submit();

    struct Pic { std::vector<uint16_t> c, m; std::vector<float> d; };
    auto make = [ow, oh](unsigned f) { Pic p; p.c.resize(1280 * 720 * 4); p.m.resize(1280 * 720 * 2); p.d.resize(1280 * 720); const int j = f % 240, q = j % 72; VaryFrame(f / 240, j, 1280, 720, 1280.0f / (float)ow, 720.0f / (float)oh, Halton(q + 1, 2) - 0.5f, Halton(q + 1, 3) - 0.5f, p.c.data(), p.d.data(), p.m.data()); return p; };
    std::map<unsigned, std::future<Pic>> ahead;
    unsigned since = 0, last = 0; std::vector<double> ms; double part[34]{};
    for (unsigned f = 0; f < total; f++) {
        for (unsigned k = f; k < std::min(total, f + 7); k++) if (!ahead.count(k)) ahead[k] = std::async(std::launch::async, make, k);
        Pic p = ahead[f].get(); ahead.erase(f); Frame F = frames[f];
        const int scene = f / 240, j = f % 240; if (VaryReset(scene, j)) last = f; since = f - last;
        if (rules) {      // Everything from frame 0, the jitter, the reset flag and two counters. Nothing recorded per frame is used.
            F = frames[0]; const unsigned reset = since == 0, o = j % 2, e = reset ? 80 : 81, color_ = 1;
            const unsigned out[11] = {e, 80, color_, 73, 74, 82 + o, 84 + o, 85 - o, 75, 83 - o, 86}, inl[8] = {e, 80, 80, 73, 74, 82 + o, color_, 86};
            memcpy(F.out, out, sizeof(out)); memcpy(F.inlo, inl, sizeof(inl)); F.expo = !o;
            const float jx = Halton(j % 72 + 1, 2) - 0.5f, jy = Halton(j % 72 + 1, 3) - 0.5f, cx = jx - 0.5f, cy = jy - 0.5f;
            auto put = [](unsigned char* at, unsigned word, const void* v) { memcpy(at + word * 4, v, 4); };
            put(F.ubo[3], 6, &jx); put(F.ubo[3], 7, &jy); put(F.ubo[3], 8, &reset);
            unsigned char* q = F.par + 11 * 256; put(q, 4, &cx); put(q, 5, &cy); put(q, 8, &reset);
            for (int b = 3; b <= 7; b++) for (int k = 0; k < 3; k++) { const unsigned v = lay.shift[std::min(b, 10 - b) - 3][since % 8][k]; put(F.par + b * 256, k == 2 ? 44 : 14 + k, &v); }
        }
        auto crc = [](const void* d, U n) { U c = 0; for (U i = 0; i < n; i += 8) { U v; memcpy(&v, (const char*)d + i, 8); c = _mm_crc32_u64(c, v); } return unsigned(c); };
        memcpy(staging.p, p.c.data(), 1280 * 720 * 8); memcpy(staging.p + 1280 * 720 * 8, p.d.data(), 1280 * 720 * 4); memcpy(staging.p + 1280 * 720 * 12, p.m.data(), 1280 * 720 * 4);
        for (int i = 0; i < 5; i++) memcpy(ubo.p + i * 512, F.ubo[i], 288); memcpy(ubo.p + 4096, F.par, 3328);
        VK(vkResetDescriptorPool(dev, pool, 0)); VK(vkBeginCommandBuffer(cb, &begin)); vkCmdResetQueryPool(cb, query, 0, 40);
        U at = 0; for (auto t : {&color, &im[73], &im[74]}) { VkBufferImageCopy r{}; r.bufferOffset = at; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {1280, 720, 1}; vkCmdCopyBufferToImage(cb, staging.b, t->i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); at += t == &color ? 1280 * 720 * 8 : 1280 * 720 * 4; }
        VkBufferCopy pc{4096, roles[4].offset, 3328}; vkCmdCopyBuffer(cb, ubo.b, arena.b, 1, &pc); barrier();
        auto A = [&](int i) { return Arg{ubo.b, U(i) * 512, 288, nullptr}; }; auto I = [&](unsigned id) { return Arg{nullptr, 0, 0, get(id)}; }; auto S = [&](const Buf& b) { return Arg{b.b, 0, b.n, nullptr}; };
        unsigned q = 0; auto stamp = [&] { vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, query, q++); };
        stamp();
        if (F.expo) {
            run(sum, descriptors(sum, {{0, A(0)}, {32, {nullptr, 0, 0, color.v}}, {64, S(sums)}}), nullptr, lay.expo, 1);
            run(reduce, descriptors(reduce, {{0, A(1)}, {32, S(sums)}, {64, S(reduced)}, {65, S(reduced)}}), nullptr, 1, 1);
            run(expo, descriptors(expo, {{0, A(2)}, {32, S(reduced)}, {64, I(80)}}), nullptr, 1, 1);
        }
        stamp();
        std::map<unsigned, Arg> in{{0, A(3)}, {64, {arena.b, roles[5].offset, roles[5].size, nullptr}}}; for (int i = 0; i < 8; i++) in[32 + i] = I(F.inlo[i]);
        run(input, descriptors(input, in), nullptr, lay.in_x, lay.in_y); stamp();
        const unsigned ph8 = since % 8;
        for (unsigned s = 0; s < 28; s++) {
            const uint32_t g[3] = {lay.grid[ph8][s][0], lay.grid[ph8][s][1], 1}; KRange r[8]; KPayload out; for (int i = 0; i < 8; i++) r[i] = {spans[s * 8 + i].off, spans[s * 8 + i].n};
            REQUIRE(k_ranges(s, windows, windows[1].end, r, &out)); const auto& w = windows[s >= 11 && s < 24]; const Arg win{arena.b, w.start, w.end - w.start, nullptr};
            std::map<unsigned, Arg> a{{12, win}, {13, win}, {14, win}}; if (s == 27) for (int i = 0; i < 11; i++) a[1 + i] = I(F.out[i]);
            if (getenv("K_SHOW") && f < 2) { fprintf(stderr, "S %u %u %ux%u", f, s, g[0], g[1]); for (int i = 0; i < 8; i++) fprintf(stderr, " %llu+%u", (unsigned long long)out.offsets[i], out.lengths[i]); fprintf(stderr, "\n"); }
            run(net[s], descriptors(net[s], a), &out, g[0], g[1]); stamp();
        }
        run(keep, descriptors(keep, {{0, A(4)}, {32, I(80)}, {64, I(81)}}), nullptr, 1, 1); stamp();
        VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {ow, oh, 1}; vkCmdCopyImageToBuffer(cb, im[75].i, VK_IMAGE_LAYOUT_GENERAL, back.b, 1, &r);
        submit(); U t[40]; VK(vkGetQueryPoolResults(dev, query, 0, q, sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        ms.push_back((t[q - 1] - t[0]) * props.limits.timestampPeriod * 1e-6); for (unsigned i = 1; i < q; i++) part[i - 1] += (t[i] - t[i - 1]) * props.limits.timestampPeriod * 1e-6;
        if (getenv("K_DUMP")) { char nm[64]; sprintf(nm, "out-%d-%03d.rgba", scene, j); FILE* o = fopen(nm, "wb"); fwrite(back.p, 1, back.n, o); fclose(o); }
        printf("%d %d %08x %08x %08x %08x\n", scene, j, crc(back.p, back.n), crc(p.c.data(), p.c.size() * 2), crc(p.d.data(), p.d.size() * 4), crc(p.m.data(), p.m.size() * 2)); fflush(stdout);
    }
    std::sort(ms.begin(), ms.end()); fprintf(stderr, "GPU ms: median %.3f min %.3f, subgroup %u, %s\n", ms[ms.size() / 2], ms[0], forced, props.deviceName);
    const char* names[] = {"exposure", "input"}; for (unsigned i = 0; i < 31; i++) fprintf(stderr, " %s %.3f", i < 2 ? names[i] : i < 30 ? steps[i - 2].name : "copy", part[i] / ms.size()); fprintf(stderr, "\n");
    _Exit(0);
}
