// SPDX-License-Identifier: GPL-3.0-only
// Exercise the actual K command recorder without the PS5 SDK or any model files.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
namespace menu {
#define G6_MVVIEW 1
#define G6_HELIXSR_K_BYOF 1
#define MENU_UPS_LIVE(v) ((v) != UPS_OFF)
#define flog(...) ((void)0)
enum { IT_UPSCALER, UPS_OFF, UPS_TAA, UPS_HELIXSR_K = 5, UPS_HELIXSR_K_HYBRID, OUT_1440, OUT_4K };
static int g_ival[1], g_render_size, g_out_pick, mask;
static unsigned g_menu_values, g_menu_values_applied, g_ul_boot_rh;
static bool menu_k_native_4k, g_ul_ready, g_ab, g_ab_pick;
static bool ab_compare_on(bool on) { return on; }
static bool menu_out_live() { return g_ul_ready && g_ul_boot_rh != 720; }
static unsigned hxk_input_mask() { return mask; }
static bool hxk_f4_any_present() { return mask != 0; }
static std::set<std::string> switches;
static bool sw_on(const char *key) { return switches.count(key); }
static void sw_set(const char *key, bool on) { if (on) switches.insert(key); else switches.erase(key); }
static bool flag_on(const char *key) { return switches.count(std::string("/data/ps5-fg-") + key); }
static void flag_set(const char *key, bool on) { sw_set((std::string("/data/ps5-fg-") + key).c_str(), on); }
#include "sizes.inc"
#undef flog
#undef MENU_UPS_LIVE
#undef G6_HELIXSR_K_BYOF
#undef G6_MVVIEW

static void test()
{
    g_ul_ready = true;
    for (int ups : {UPS_HELIXSR_K, UPS_HELIXSR_K_HYBRID})
    for (int boot : {1440, 1080, 720})
    for (mask = 0; mask <= 3; ++mask)
    for (int pick : {0, 1, 2})
    for (bool keep : {false, true}) {
        const bool hybrid = ups == UPS_HELIXSR_K_HYBRID;
        g_ul_boot_rh = boot;
        const int eligible = boot == 720 ? mask & 1 : mask;
        const bool allowed = eligible && !(hybrid && boot == 720);
        assert(menu_k_allowed(ups) == allowed);
        switches.clear();
        sw_set(UL_FLAG_KEEP, keep);
        g_menu_values = g_menu_values_applied = 0;
        g_ival[0] = ups;
        g_out_pick = hybrid ? OUT_4K : OUT_1440;
        g_render_size = pick;
        const bool fixed = menu_k_sizes();
        assert(fixed == !(hybrid && boot == 720));
        if (!allowed) {
            assert(!g_menu_values && g_render_size == pick);
            continue;
        }
        const int current = pick ? pick : boot == 1080 ? 1 : boot == 720 ? 2 : 0;
        const int expected = eligible == 2 || (eligible == 3 && current == 1) ? 1 : 2;
        assert(g_render_size == expected && g_menu_values == unsigned(current != expected));
        write_picks();
        g_menu_values_applied = g_menu_values;
        assert(sw_on(UL_FLAG_1080) == (expected == 1) && sw_on(UL_FLAG_720) == (expected == 2));
        assert(sw_on(UL_FLAG_OUT4K) == hybrid);
        for (int reopen = 0; reopen < 2; ++reopen) {
            const auto before = switches;
            read_picks();
            assert(g_ival[0] == ups && menu_k_sizes() && g_render_size == expected);
            assert(g_menu_values == g_menu_values_applied);
            write_picks(); // unrelated row changed
            assert(switches == before);
            ul_start_native();
            if (!keep) {
                assert(!sw_on(UL_FLAG_720) && !sw_on(UL_FLAG_1080) && !sw_on(UL_FLAG_OUT4K));
                break;
            }
            assert(switches == before);
        }
    }
    // Transient 4K selection, immediate undo, then a render-only change.
    g_ul_boot_rh = 1440;
    mask = 3;
    switches.clear();
    g_render_size = 2;
    for (int ups : {UPS_HELIXSR_K_HYBRID, UPS_HELIXSR_K, UPS_HELIXSR_K}) {
        g_ival[0] = ups;
        g_out_pick = ups == UPS_HELIXSR_K ? OUT_1440 : OUT_4K;
        assert(menu_k_sizes());
        write_picks();
        assert(sw_on(UL_FLAG_OUT4K) == (ups == UPS_HELIXSR_K_HYBRID));
        assert(sw_on(UL_FLAG_720) == (g_render_size == 2));
        assert(sw_on(UL_FLAG_1080) == (g_render_size == 1));
        if (ups == UPS_HELIXSR_K) g_render_size = 1;
    }
    // Legacy Hybrid defaults and conflicting flags.
    switches = {UL_FLAG_TAA, UL_FLAG_KEEP, "/data/ps5-fg-upscaler-helixsr-k-hybrid"};
    ul_start_native();
    assert(sw_on(UL_FLAG_720) && sw_on(UL_FLAG_OUT4K) && !sw_on(UL_FLAG_1080));
    sw_set(UL_FLAG_1080, true);
    ul_start_native();
    assert(!sw_on(UL_FLAG_720) && sw_on(UL_FLAG_1080) && sw_on(UL_FLAG_OUT4K));
    // A pack rescan queues one write, ends R1, and cannot cause a later surprise reset.
    g_ul_boot_rh = 1080;
    mask = 3;
    read_picks();
    g_menu_values = g_menu_values_applied = 0;
    assert(menu_k_sizes() && g_render_size == 1 && !g_menu_values);
    mask = 1;
    g_ab = true;
    assert(menu_k_sizes() && g_render_size == 2 && g_menu_values == 1 && g_ab_pick);
    assert(menu_k_sizes() && g_menu_values == 1);
    write_picks();
    g_menu_values_applied = 1;
    read_picks();
    assert(menu_k_sizes() && g_render_size == 2 && g_menu_values == 1);
    g_ul_ready = false;
    mask = 2;
    assert(!menu_k_allowed(UPS_HELIXSR_K) && !menu_k_sizes() && g_menu_values == 1);
    g_ul_ready = true;
    assert(menu_k_sizes() && g_render_size == 1 && g_menu_values == 2);
    g_ival[0] = UPS_HELIXSR_K;
    menu_k_native_4k = true;
    assert(!menu_k_sizes() && g_out_pick == OUT_4K);
    puts("K launch, mask, reopen, rescan and Keep after restart PASS");
}
} // namespace menu

using VkCommandBuffer = int;
using VkDescriptorSet = int;
using VkPipelineLayout = int;
enum { F4_RING = 8, HXK_PIPE_PAR = 33, HXK_PIPE_EASU, VK_PIPELINE_BIND_POINT_COMPUTE, VK_SHADER_STAGE_COMPUTE_BIT };
#include "enum.inc"
static_assert(HXK_FIN_EASU == 0 && HXK_FIN_LANCZOS2_AR == 1 && HXK_FIN_CATMULL_ROM == 2 && HXK_FIN_JINC2_AR == 3 &&
              HXK_FIN_LS1 == 4 && HXK_FIN_COUNT == 5 && HXK_SPATIAL == 3);
static int hxk_finish;
struct f4_slot { unsigned hx_phase; bool hxk_reset, hxk_origin; };
namespace hxk { struct Push { uint32_t words[24]; }; }
struct HxkLayout { uint32_t expo, in_x, in_y, grid[8][28][2]; };
static struct {
    uint64_t origin, reset_seq;
    unsigned need_reset;
    bool hybrid, ls1;
    struct { int pl, pipe, set; } spatial[HXK_SPATIAL], ls1_pass[3];
    struct { struct { HxkLayout layout; } h; hxk::Push push[28]; } model;
    struct { bool has_push; } meta[33];
    int set_par[8], set_expo[3], set_input[8][4], set_out[4], set_net[27], set_keep, easu;
} hxk_live;
static struct { int pipe[35], pl[35]; } g_f4;
static int current, count, tail, combo, tail_pipe;
static void vkCmdBindPipeline(int, int, int p) { current = p; }
static void vkCmdBindDescriptorSets(int, int, int pl, int, int, const int *set, int, void *)
{
    assert(pl == current);
    if (pl >= 40) assert(*set == pl + 100);
    if (pl == 32) assert(*set == combo);
    if (pl == 34) assert(*set == 99);
}
static void vkCmdPushConstants(int, int pl, int, int, unsigned size, const void *pc)
{
    if (pl != 34 && pl < 60) { assert(size == 96); return; }
    const struct { int32_t dims[4]; float sharp, anti; } expected = {{2560,1440,3840,2160},0.65f,1.f};
    assert(size == 24 && !memcmp(pc, &expected, size));
}
static void vkCmdDispatch(int, unsigned x, unsigned y, unsigned z)
{
    static const unsigned ls1_groups[3][2] = {{320, 180}, {160, 90}, {480, 270}};
    if (current >= 60) { // a spatial finish: EASU's groups
        assert(!tail && x == 480 && y == 270 && z == 1);
        ++count; ++tail; tail_pipe = current;
        return;
    }
    if (current >= 40) {
        tail_pipe = 40;
        assert(tail == current - 40 && x == ls1_groups[tail][0] && y == ls1_groups[tail][1] && z == 1);
        ++count; ++tail;
        return;
    }
    assert(!tail && z == 1);
    ++count;
    if (current == 34) { assert(x == 480 && y == 270); ++tail; tail_pipe = 34; }
}
#include "record.inc"

// The finish's switches, its fallback and its build steps, from the same source.
namespace finish {
enum { F4_NVAR = 8 };
static constexpr uint32_t HXK_LS1_BYTES = 44237056;
namespace ls1 { enum { SHARPNESS = 5 }; }
static std::set<std::string> flags;
static bool sw_on(const char *p) { assert(strlen(p) < 64); return flags.count(p) != 0; }
static struct { uint32_t scratch; } f4_var_tab[F4_NVAR];
static struct { bool hybrid, ls1; int spatial_built, ls1_built; } hxk_live;
static struct { int step; bool pipe[35]; } g_f4;
static uint32_t hxk_hybrid_bytes[2];
static int logs, fail_at, easu, passes, spatials, fail_spatial = -1;
#define F4L(...) (++logs, (void)snprintf(nullptr, 0, __VA_ARGS__))
#define flog(p, ...) ((void)(p), (void)snprintf(nullptr, 0, __VA_ARGS__))
#include "pick.inc"
#include "drop.inc"
static void hxk_ls1_free_resources() { hxk_live.ls1_built = 0; }
static bool hxk_ls1_compile(int pass) { assert(pass == passes); ++passes; return pass != fail_at; }
static bool hxk_spatial_compile(int i)
{
    assert(g_f4.pipe[34] && !passes && i == spatials); // after EASU, before LS1, one each
    ++spatials;
    return i != fail_spatial;
}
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
    hxk_hybrid_bytes[1] = 2000 + (with_ls1 ? HXK_LS1_BYTES : 0);
    hxk_hybrid_bytes[0] = 1000 + (with_ls1 ? HXK_LS1_BYTES : 0);
    hxk_live = {true, with_ls1, 0, 0};
    g_f4 = {34, {}};
    logs = easu = passes = spatials = 0;
    fail_at = fail;
    int n = 0;
    while (g_f4.step == 34 && ++n < 10)
        if (!stage(g_f4.step++)) return 0;
    assert(easu == 1 && spatials == 3 && g_f4.step == 35);
    return n;
}
static void test()
{
    const std::string f = HXK_LS1_FLAG, pack = HXK_LS1_PACK;
    assert(hxk_ls1_pick() == 0 && hxk_finish_pick() == HXK_FIN_EASU && hxk_ls1_menu() == 0);
    flags = {pack, f + "-sharp4"};
    assert(hxk_ls1_pick() == 0 && hxk_ls1_menu() == 1); // no opt-in
    flags = {pack, f};
    assert(hxk_ls1_pick() == 3); // sharpness 2
    for (int i = 0; i < 5; ++i) {
        flags = {pack, f, f + "-sharp" + char('0' + i)};
        assert(hxk_ls1_pick() == i + 1 && hxk_finish_pick() == HXK_FIN_LS1);
    }
    // Every finish by the menu's switches, live, and what a poll asks of the chain: only LS1 asks for a rebuild.
    const char *const sw[HXK_FIN_COUNT] = {nullptr, "/data/ps5-fg-hxk-finish-lanczos", "/data/ps5-fg-hxk-finish-catmull",
                                           "/data/ps5-fg-hxk-finish-jinc", "/data/ps5-fg-hxk-ls1"};
    logs = 0;
    int changes = 0;
    for (int from = 0; from < HXK_FIN_COUNT; ++from)
        for (int to = 0; to < HXK_FIN_COUNT; ++to)
            for (int k : {from, to}) {
                flags = {pack};
                if (sw[k]) flags.insert(sw[k]);
                changes += k != hxk_finish;
                hxk_finish_poll();
                hxk_finish_poll(); // no second line
                assert(hxk_finish == k && hxk_requested_ls1 == (k == HXK_FIN_LS1 ? 3 : 0) && logs == changes);
            }
    // LS1's switch wins a mix. Its pack gone: EASU, no rebuild asked for, not the other switch
    flags = {pack, f, sw[1], sw[3]};
    assert(hxk_finish_pick() == HXK_FIN_LS1);
    flags.erase(pack);
    hxk_finish_poll();
    assert(hxk_finish == HXK_FIN_EASU && !hxk_requested_ls1 && hxk_ls1_menu() == 0);
    // The menu's state: picked and applied but not ready is refused, not yet applied is not
    flags = {pack, f};
    hxk_finish_poll();
    hxk_ls1 = 0, hxk_ls1_ready = false;
    assert(hxk_ls1_menu() == 1);
    hxk_ls1 = 3;
    assert(hxk_ls1_menu() == 2);
    hxk_ls1_ready = true;
    assert(hxk_ls1_menu() == 1);
    flags.clear();
    assert(build(false, -1) == 4 && passes == 0 && logs == 0);
    for (fail_spatial = 0; fail_spatial < 3; ++fail_spatial) // one line each, the chain goes on
        for (int with : {0, 1})
            assert(build(with != 0, -1) == (with ? 7 : 4) && logs == 1 && passes == 3 * with && hxk_live.ls1 == (with != 0));
    fail_spatial = -1;
    assert(build(true, -1) == 7 && passes == 3 && hxk_live.ls1 && hxk_live.ls1_built == 3);
    for (int i = 0; i < 3; ++i) { // any LS1 pipeline fails: EASU, its smaller size, one log line, no failed chain
        assert(build(true, i) == i + 5 && passes == i + 1 && logs == 1);
        assert(!hxk_live.ls1 && !hxk_ls1_ready && hxk_hybrid_bytes[0] == 1000 && hxk_hybrid_bytes[1] == 2000 && f4_var_tab[7].scratch == 2000 && f4_var_tab[6].scratch == 1000);
    }
    assert(!hxk_ls1_drop("again") && hxk_hybrid_bytes[0] == 1000 && hxk_hybrid_bytes[1] == 2000 && f4_var_tab[7].scratch == 2000);
    for (int i : {0, 1}) {
        assert(build(true, -1) == 7);
        hxk_hybrid_bytes[i] = 0;
        assert(hxk_ls1_drop("pool refusal") && !hxk_ls1_drop("again"));
        assert(!f4_var_tab[6+i].scratch && f4_var_tab[7-i].scratch == (i ? 1000u : 2000u));
    }
    assert(build(true, -2) == 0); // EASU itself failed, as before
}
} // namespace finish

// The finish's descriptor sets, from the same source: every one reads K's 1440p image and writes the TAA output, and
// Catmull-Rom alone gets the linear sampler.
namespace sets {
enum { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER = 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER };
using VkDescriptorType = int;
enum { MID = 100, OUT = 103, POINT = 200, LINEAR = 201 };
struct Pass { int dsl, pipe, set, pl; };
static struct {
    bool hybrid, ls1;
    int easu, mid_view, point, linear, const_ubo, ls1_view[2];
    Pass spatial[HXK_SPATIAL], ls1_pass[3];
    int ls1_img[2], ls1_img_a[2], ls1_built;
    uint64_t ls1_charge;
} hxk_live;
static struct { int dview[4], dev, va; uint64_t bytes; } g_f4;
static int freed;
static constexpr int VK_NULL_HANDLE = 0;
static void vkDestroyImageView(int,int,void*) { ++freed; }
static void vmaDestroyImage(int,int,int) { ++freed; }
static void vkDestroyPipeline(int,int,void*) { ++freed; }
static void vkDestroyPipelineLayout(int,int,void*) { ++freed; }
static void vkDestroyDescriptorSetLayout(int,int,void*) { ++freed; }
#include "free.inc"
struct Bind { int type, view, sampler; };
static std::map<int, std::map<int, Bind>> written;
static int next, fail_set, logs;
static bool hxk_f4_alloc_set(int, int *out) { return (*out = ++next) != fail_set; }
static bool hxk_f4_alloc_set(const int *, int *out) { return (*out = ++next) != fail_set; }
static void hxk_f4_wimg(int set, int b, int type, int view, int sampler = 0)
{
    assert(set && !written[set].count(b));
    written[set][b] = {type, view, sampler};
}
static void hxk_f4_wbuf(int set, int b, int type, int, int, int) { written[set][b] = {type, 0, 0}; }
static void hxk_ls1_drop(const char *) { hxk_live.ls1 = false; }
static const char *const HXK_FIN_NAMES[HXK_FIN_COUNT] = {"EASU", "Lanczos2-AR", "Catmull-Rom", "Jinc2-AR", "LS1"};
static bool run()
{
#include "sets.inc"
    return true;
}
static void one(int set, int sampler)
{
    const auto &w = written.at(set);
    assert(w.size() == 2);
    assert(w.at(0).type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER && w.at(0).view == MID && w.at(0).sampler == sampler);
    assert(w.at(1).type == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE && w.at(1).view == OUT);
}
static void test()
{
    for (int ls1 : {0, 1})
        for (int missing = -1; missing < HXK_SPATIAL; ++missing) {
            written.clear();
            next = logs = 0;
            hxk_live = {true, ls1 != 0, 0, MID, POINT, LINEAR, 1, {101, 102}, {}, {}, {}, {}, 0, 0};
            g_f4.dview[3] = OUT;
            for (int i = 0; i < HXK_SPATIAL; ++i) hxk_live.spatial[i].pipe = i != missing;
            assert(run() && logs == 1);
            one(hxk_live.easu, POINT);
            for (int i = 0; i < HXK_SPATIAL; ++i)
                if (i == missing) assert(!hxk_live.spatial[i].set);
                else one(hxk_live.spatial[i].set, i + 1 == HXK_FIN_CATMULL_ROM ? LINEAR : POINT);
            assert(next == 1 + 3 - (missing >= 0) + 3 * ls1);
            int combined = 0; // f4_dpool_make has 8
            for (const auto &s : written)
                for (const auto &b : s.second) combined += b.second.type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            assert(combined == 4 - (missing >= 0) + 4 * ls1);
        }
    for (fail_set = 5; fail_set <= 7; ++fail_set) {
        written.clear();
        next = freed = 0;
        hxk_live = {true, true, 0, MID, POINT, LINEAR, 1, {101,102}, {}, {}, {1,2}, {3,4}, 3, 99};
        for (auto &p : hxk_live.spatial) p.pipe = 1;
        for (auto &p : hxk_live.ls1_pass) p = {1,2,0,3};
        g_f4.bytes = 123;
        assert(run() && !hxk_live.ls1 && freed == 13 && g_f4.bytes == 24);
        hxk_ls1_free_resources();
        assert(freed == 13 && g_f4.bytes == 24);
    }
    fail_set = 3;
    next = 0;
    written.clear();
    assert(!run());
}
#undef F4L
} // namespace sets
int main()
{
    finish::test();
    sets::test();
    menu::test();
    for (int i=0; i<35; ++i) g_f4.pipe[i] = g_f4.pl[i] = i;
    for (int i=0; i<4; ++i) hxk_live.set_out[i] = i;
    hxk_live.easu = 99;
    for (int i=0; i<3; ++i) hxk_live.ls1_pass[i] = {40+i, 40+i, 140+i}, hxk_live.spatial[i] = {60+i, 60+i, 160+i};
    for (int pick=0; pick<HXK_FIN_COUNT; ++pick) // LS1 picked with ls1 false: its pack was refused, EASU
    for (int finish=0; finish<4; ++finish) { // K, K with a stale LS1 bit, Hybrid, Hybrid built with LS1
        const int hybrid = finish >= 2, tails = finish == 3 ? 3 : hybrid;
        hxk_finish = pick;
        const int want = !hybrid ? 0 : finish == 3 ? 40 : pick >= 1 && pick <= 3 ? 59 + pick : 34;
        hxk_live.hybrid = hybrid;
        hxk_live.ls1 = finish & 1;
        hxk_live.reset_seq = 0;
        for (unsigned i=0; i<16; ++i) {
            f4_slot slot{};
            hxk_live.need_reset = i == 9;
            combo = 2*(i%2) + (i == 0 || i == 9);
            count = tail = tail_pipe = 0;
            int recorded = hxk_f4_record_slot(0, i, slot);
            assert(recorded == count && count == (i%2 ? 31 : 34) + tails && tail == tails && tail_pipe == want);
            assert(slot.hxk_reset == (i == 0 || i == 9) && slot.hxk_origin == (i == 0));
            assert(slot.hx_phase == (i >= 9 ? i-9 : i%8));
        }
    }
    // Switched between two blocks: the very next one has it, nothing else about the block changes. No pipeline: EASU
    hxk_live.hybrid = true;
    hxk_live.ls1 = false;
    for (unsigned i=0; i<40; ++i) {
        const int pick = int(i*3 % 5);
        const bool gone = i >= 20 && pick == 2;
        hxk_live.spatial[1].pipe = gone ? 0 : 61;
        __atomic_store_n(&hxk_finish, pick, __ATOMIC_RELEASE);
        f4_slot slot{};
        combo = 2*(i%2) + (i == 0);
        hxk_live.reset_seq = 0;
        count = tail = tail_pipe = 0;
        assert(hxk_f4_record_slot(0, i, slot) == (i%2 ? 32 : 35) && slot.hx_phase == i%8);
        assert(tail_pipe == (pick >= 1 && pick <= 3 && !gone ? 59 + pick : 34));
    }
    puts("K and Hybrid (EASU, Lanczos2-AR, Catmull-Rom, Jinc2-AR, LS1) PASS: samplers, live switch, sizes, native diagnostic, parity, reset, phase, push ABI, dispatch counts, finish switches and fallback");
}
