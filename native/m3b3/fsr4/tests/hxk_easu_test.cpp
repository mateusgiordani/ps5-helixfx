// SPDX-License-Identifier: GPL-3.0-only
// Exercise the actual K command recorder without the PS5 SDK or any model files.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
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
    bool hybrid, ls1;
    struct { int pl, pipe, set; } ls1_pass[3];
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
    if (pl >= 40) assert(*set == pl + 10);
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
    static const unsigned ls1_groups[3][2] = {{320, 180}, {160, 90}, {480, 270}};
    if (current >= 40) {
        assert(tail == current - 40 && x == ls1_groups[tail][0] && y == ls1_groups[tail][1] && z == 1);
        ++count; ++tail;
        return;
    }
    assert(!tail && z == 1);
    ++count;
    if (current == 34) { assert(x == 480 && y == 270); ++tail; }
}
#include "record.inc"

// The finish's switches, its fallback and its build steps, from the same source.
namespace finish {
enum { F4_NVAR = 7 };
static constexpr uint32_t HXK_LS1_BYTES = 44237056;
namespace ls1 { enum { SHARPNESS = 5 }; }
static std::set<std::string> flags;
static bool sw_on(const char *p) { assert(strlen(p) < 64); return flags.count(p) != 0; }
static struct { uint32_t scratch; } f4_var_tab[F4_NVAR];
static struct { bool hybrid, ls1; int ls1_built; } hxk_live;
static struct { int step; bool pipe[35]; } g_f4;
static uint32_t hxk_hybrid_bytes;
static int logs, fail_at, easu, passes;
#define F4L(...) (++logs, (void)snprintf(nullptr, 0, __VA_ARGS__))
#include "pick.inc"
#include "drop.inc"
static bool hxk_ls1_compile(int pass) { assert(pass == passes); ++passes; return pass != fail_at; }
static bool compile_easu(int k) { ++easu; return g_f4.pipe[k] = fail_at != -2; }
static bool stage(int k)
{
#include "stage.inc"
        const bool ok = compile_easu(k);
#include "again.inc"
    }
    assert(!"EASU stage only");
    return false;
}
static int build(bool with_ls1, int fail) // steps taken for stage 34, 0: the chain failed
{
    hxk_ls1_ready = with_ls1;
    hxk_hybrid_bytes = 1000 + (with_ls1 ? HXK_LS1_BYTES : 0);
    hxk_live = {true, with_ls1, 0};
    g_f4 = {34, {}};
    logs = easu = passes = 0;
    fail_at = fail;
    int n = 0;
    while (g_f4.step == 34 && ++n < 10)
        if (!stage(g_f4.step++)) return 0;
    assert(easu == 1 && g_f4.step == 35);
    return n;
}
static void test()
{
    (void)hxk_ls1, (void)hxk_requested_ls1;
    const std::string f = HXK_LS1_FLAG;
    assert(hxk_ls1_pick() == 0);
    flags = {f + "-sharp4"};
    assert(hxk_ls1_pick() == 0); // no opt-in
    flags = {f};
    assert(hxk_ls1_pick() == 3); // sharpness 2
    for (int i = 0; i < 5; ++i) { flags = {f, f + "-sharp" + char('0' + i)}; assert(hxk_ls1_pick() == i + 1); }
    assert(build(false, -1) == 1 && passes == 0 && logs == 0);
    assert(build(true, -1) == 4 && passes == 3 && hxk_live.ls1 && hxk_live.ls1_built == 3);
    for (int i = 0; i < 3; ++i) { // any LS1 pipeline fails: EASU, its smaller size, one log line, no failed chain
        assert(build(true, i) == i + 2 && passes == i + 1 && logs == 1);
        assert(!hxk_live.ls1 && !hxk_ls1_ready && hxk_hybrid_bytes == 1000 && f4_var_tab[6].scratch == 1000);
    }
    assert(!hxk_ls1_drop("again") && hxk_hybrid_bytes == 1000);
    assert(build(true, -2) == 0); // EASU itself failed, as before
}
#undef F4L
} // namespace finish
int main()
{
    finish::test();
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
    for (int i=0; i<3; ++i) hxk_live.ls1_pass[i] = {40+i, 40+i, 50+i};
    for (int finish=0; finish<4; ++finish) { // K, K with a stale LS1 bit, Hybrid EASU, Hybrid LS1
        const int hybrid = finish >= 2, tails = finish == 3 ? 3 : hybrid;
        hxk_live.hybrid = hybrid;
        hxk_live.ls1 = finish & 1;
        hxk_live.reset_seq = 0;
        for (unsigned i=0; i<16; ++i) {
            f4_slot slot{};
            hxk_live.need_reset = i == 9;
            combo = 2*(i%2) + (i == 0 || i == 9);
            count = tail = 0;
            int recorded = hxk_f4_record_slot(0, i, slot);
            assert(recorded == count && count == (i%2 ? 31 : 34) + tails && tail == tails);
            assert(slot.hxk_reset == (i == 0 || i == 9) && slot.hxk_origin == (i == 0));
            assert(slot.hx_phase == (i >= 9 ? i-9 : i%8));
        }
    }
    puts("K and Hybrid (EASU, LS1) PASS: sizes, native diagnostic, parity, reset, phase, push ABI, dispatch counts, finish switches and fallback");
}
