// SPDX-License-Identifier: GPL-3.0-only
// Exercise the actual K command recorder without the PS5 SDK or any model files.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
enum { IT_UPSCALER, UPS_HELIXSR_K = 5, UPS_HELIXSR_K_HYBRID, OUT_1440, OUT_4K };
static int g_ival[1], g_render_size, g_out_pick;
static bool menu_k_native_4k;
#include "sizes.inc"

using VkCommandBuffer = int;
using VkDescriptorSet = int;
using VkPipelineLayout = int;
enum { F4_RING = 8, HXK_PIPE_PAR = 33, HXK_PIPE_EASU, VK_PIPELINE_BIND_POINT_COMPUTE, VK_SHADER_STAGE_COMPUTE_BIT };
struct f4_slot { unsigned hx_phase; bool hxk_reset, hxk_origin; };
namespace hxk { struct Push { uint32_t words[24]; }; }
struct HxkLayout { uint32_t expo, in_x, in_y, grid[8][28][2]; };
static struct {
    uint64_t origin, reset_seq;
    unsigned need_reset;
    bool hybrid;
    struct { struct { HxkLayout layout; } h; hxk::Push push[28]; } model;
    struct { bool has_push; } meta[33];
    int set_par[8], set_expo[3], set_input[8][4], set_out[4], set_net[27], set_keep, easu;
} hxk_live;
static struct { int pipe[35], pl[35]; } g_f4;
static int current, count, tail, combo;
static void vkCmdBindPipeline(int, int, int p) { current = p; }
static void vkCmdBindDescriptorSets(int, int, int pl, int, int, const int *set, int, void *)
{
    assert(pl == current);
    if (pl == 32) assert(*set == combo);
    if (pl == 34) assert(*set == 99);
}
static void vkCmdPushConstants(int, int pl, int, int, unsigned size, const void *pc)
{
    if (pl != 34) { assert(size == 96); return; }
    const struct { int32_t dims[4]; float sharp, anti; } expected = {{2560,1440,3840,2160},0.65f,1.f};
    assert(size == 24 && !memcmp(pc, &expected, size));
}
static void vkCmdDispatch(int, unsigned x, unsigned y, unsigned z)
{
    assert(!tail && z == 1);
    ++count;
    if (current == 34) { assert(x == 480 && y == 270); ++tail; }
}
#include "record.inc"
int main()
{
    g_ival[0] = UPS_HELIXSR_K_HYBRID;
    assert(menu_k_sizes() && g_render_size == 2 && g_out_pick == OUT_4K);
    g_ival[0] = UPS_HELIXSR_K;
    assert(menu_k_sizes() && g_out_pick == OUT_1440);
    menu_k_native_4k = true;
    g_out_pick = OUT_4K;
    assert(!menu_k_sizes() && g_out_pick == OUT_4K);
    for (int i=0; i<35; ++i) g_f4.pipe[i] = g_f4.pl[i] = i;
    for (int i=0; i<4; ++i) hxk_live.set_out[i] = i;
    hxk_live.easu = 99;
    for (int hybrid=0; hybrid<2; ++hybrid) {
        hxk_live.hybrid = hybrid;
        hxk_live.reset_seq = 0;
        for (unsigned i=0; i<16; ++i) {
            f4_slot slot{};
            hxk_live.need_reset = i == 9;
            combo = 2*(i%2) + (i == 0 || i == 9);
            count = tail = 0;
            int recorded = hxk_f4_record_slot(0, i, slot);
            assert(recorded == count && count == (i%2 ? 31 : 34) + hybrid && tail == hybrid);
            assert(slot.hxk_reset == (i == 0 || i == 9) && slot.hxk_origin == (i == 0));
            assert(slot.hx_phase == (i >= 9 ? i-9 : i%8));
        }
    }
    puts("K and Hybrid PASS: sizes, native diagnostic, parity, reset, phase, push ABI and dispatch counts");
}
