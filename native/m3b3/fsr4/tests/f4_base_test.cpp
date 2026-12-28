// SPDX-License-Identifier: GPL-3.0-only
// Fail each shared startup operation and check reverse destruction, including partial pipelines.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <cassert>
#include <cstring>
#include <vector>

using VmaAllocation = void *;
constexpr unsigned F4_RING = 8, F4_PIPE_EXP = 0;
static struct {
    int base_step, base, qf, dev, va, bytes;
    bool dead, rcas_ok, hist_ok;
    VkCommandPool cpool;
    VkCommandBuffer cmd[F4_RING];
    VkDescriptorPool dpool;
    VkSampler samp;
    VkImage ximg, dimg[4];
    VkImageView xview, dview[4];
    VmaAllocation ximg_a, dimg_a[4];
} g_f4;
static int step, fail;
static std::vector<void *> live;
template<class T> static VkResult make(T *out)
{
    *out = reinterpret_cast<T>(uintptr_t(++step));
    if (step == fail) return VK_ERROR_OUT_OF_HOST_MEMORY; // output is undefined
    live.push_back(*out);
    return VK_SUCCESS;
}
static void release_handle(void *h)
{
    assert(!live.empty() && live.back() == h);
    live.pop_back();
}
#define F4L(...) ((void)0)
#define f4_mem_report(...) ((void)0)
#define vkCreateCommandPool(dev,info,alloc,out) ((void)(info), make(out))
#define vkCreateSampler(dev,info,alloc,out) ((void)(info), make(out))
#define vkDestroySampler(dev,h,alloc) release_handle(h)
#define vkDestroyDescriptorPool(dev,h,alloc) release_handle(h)
#define vkDestroyCommandPool(dev,h,alloc) release_handle(h)
#define vkDestroyImageView(dev,h,alloc) release_handle(h)
#define vmaDestroyImage(va,h,alloc) release_handle(h)
static VkResult f4_dpool_make() { return make(&g_f4.dpool); }
static VkResult vkAllocateCommandBuffers(int, VkCommandBufferAllocateInfo *ai, VkCommandBuffer *cmd)
{
    assert(ai->commandPool == g_f4.cpool && ai->commandBufferCount == F4_RING);
    cmd[0] = reinterpret_cast<VkCommandBuffer>(uintptr_t(++step));
    return step == fail ? VK_ERROR_OUT_OF_HOST_MEMORY : VK_SUCCESS;
}
static bool f4_image(int,int,VkFormat,bool,bool,VkImage *img,VmaAllocation *a,VkImageView *view,
                     const char *,void *,bool,bool)
{
    if (make(img) != VK_SUCCESS) { *img = nullptr; return false; }
    if (make(view) != VK_SUCCESS) {
        release_handle(*img);
        *img = nullptr;
        *view = nullptr;
        return false;
    }
    *a = *img;
    ++g_f4.bytes;
    return true;
}
static void *pipeline;
static void f4_pipeline_destroy(unsigned k)
{
    assert(k == F4_PIPE_EXP);
    if (pipeline) release_handle(pipeline);
    pipeline = nullptr;
}
#if !G6_HELIXSR_BYOF_ONLY
static bool compile()
{
    // A failed compile can leave a successfully created layout behind.
    if (make(&pipeline) != VK_SUCCESS) {
        pipeline = nullptr;
        return false;
    }
    return ++step != fail;
}
#define f4_pipeline(...) compile()
#endif
#include "base.inc"

int main()
{
    for (fail = 1; fail <= (G6_HELIXSR_BYOF_ONLY ? 14 : 16); ++fail) {
        step = 0;
        g_f4 = {};
        f4_base_step();
        if (!g_f4.dead) f4_base_step();
        assert(g_f4.dead && g_f4.base == -1 && !g_f4.bytes && !g_f4.cmd[0] && live.empty());
        f4_base_unwind();
    }
}
