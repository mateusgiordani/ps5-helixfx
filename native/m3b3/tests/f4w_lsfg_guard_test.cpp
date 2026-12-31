// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../f4w_guard.h"

// Include the production init/rollback and both generation branches. Handles
// are unique ledger entries. Every injected failure must preserve the store.
using VkDevice = int;
using VmaAllocator = int;
using VmaPool = int;
using VkDescriptorSet = int;
using VkCommandBuffer = int;
using VkDescriptorType = int;
enum
{
    VK_NULL_HANDLE,
    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
    VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
    VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
    VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
    FG_TAGS_BYTES = 1024,
    FG_HUD_GROUPS = 128,
    F4S_GEN_LSFG_LIVE,
    F4S_MARK_RES, F4S_MARK_A, F4S_MARK_B, F4S_MARK_C,
    FG_STALE_RUN = 2,
    INLINE_MAX_WORDS = 49152,
    F4S_END_WORDS = 16,
    F4S_TS_ROOM = 80
};
constexpr unsigned FG_RW = 1920, FG_RH = 1080, FG_OW = 3840, FG_OH = 2160, FG_GUARD_HEADFIX = 16384;
constexpr int VK_SUCCESS = 0;
struct VmaPoolCreateInfo
{
    int memoryTypeIndex;
    uint64_t blockSize;
    int minBlockCount, maxBlockCount;
};
struct VkDescriptorPoolSize
{
    int type, n;
};
struct VkDescriptorPoolCreateInfo
{
    int type, maxSets, poolSizeCount;
    VkDescriptorPoolSize *pPoolSizes;
};
struct VkDescriptorSetAllocateInfo
{
    int type, descriptorPool, descriptorSetCount;
    int *pSetLayouts;
};
struct
{
    int dev, va;
} g_f4;
struct
{
    int type, pview, oview, paddr, oaddr;
    bool views_ok = true, rawcheck = false;
    uint64_t last_seq = ~0ull, calls_seen, cuts_seen;
    unsigned last_target, resets, zero_run;
    int build = 1;
    unsigned made_img, made_buf;
    uint64_t made_bytes, blocks, generated, held_back;
    bool slots_bad;
} g_f4t;
int g_f4t_pool;
bool g_fg_nomotion = true, g_fg_store_ready = true, g_f4wg_ready, g_es_cmds_ok = true, g_es_on = true,
     g_es_marker = true, g_es_hooked = true, g_fg_uim_search_want, g_fg_uimask_on, g_fg_uimask_reset,
     g_fg_guard_on = true, g_fg_headfix_on = true, g_fg_uim_layer_found = true, g_f4q_prev_ok = true,
     g_fg_uim_fallback = true, g_fg_hdr, g_fg_stale_on = true, g_fg_cut_on = true;
int g_mv_views[] = {1, 2, 3}, g_f4wg_pool, g_alloc_pool = 17, g_fg_snap, g_fg_keys, g_fg_masks, g_fg_pool, g_fg_dsl[14],
    g_fg_pipe[14], g_fg_playout[14], g_fg_set_snap, g_fg_set_uimask, g_f4q_gview, g_fg_sampler, g_fg_tags = 123,
    g_fg_owned_buf_n = 1, g_fg_guard_blocks;
struct
{
    int buf, alloc;
} g_fg_owned_bufs[4] = {{123, 123}};
uint64_t big = F4WG_POOL, sum = F4WG_POOL + F4WG_EXTRA + F4WG_KEEP, cap = F4WG_POOL, bytes;
bool enabled, noguard, early = true, snapshotOk = true, mapped = true, completed = true, g_fg_ui_mapped;
uint32_t width = 1920, height = 1080;
bool g_mv_pssr, g_fg_size_blocked;
unsigned g_fg_size_changes, g_fg_rw, g_fg_rh;
int fg_snap_only() { return 2; }
void mv_desc_size(unsigned, unsigned, uint32_t *w, uint32_t *h)
{
    *w = width;
    *h = height;
}
void flog(const char *, const char *, ...) {}
#include "render.inc"
int failures, step, objects, builds, refuseAt, fullAt;
unsigned long long heapRefused = 3, arenaFull = 5; // earlier rises are not the guard's
size_t tail = 32u << 20, tailCost;
bool fail() { return ++step == failures; }
bool sw_on(const char *s)
{
    if (!strcmp(s, F4WG_NOGUARD))
        return noguard;
    assert(!strcmp(s, F4WG_SWITCH));
    return enabled;
}
bool f4wg_ready() { return g_f4wg_ready; }
void f4fg_free(uint64_t *b, uint64_t *s)
{
    *b = big;
    *s = sum;
}
bool ps5vk_debug_compute_barrier(int) { return true; }
int vmaCreatePool(int, VmaPoolCreateInfo *i, int *p)
{
    assert(i->blockSize == F4WG_POOL);
    if (fail())
        return -1;
    *p = ++objects;
    return 0;
}
uint64_t f4s_pool_free(int) { return cap; }
int fg_buffer(int, uint64_t size, bool, void *)
{
    if (fail())
        return 0;
    bytes += size;
    int b = ++objects;
    g_fg_owned_bufs[g_fg_owned_buf_n++] = {b, b};
    return b;
}
int vkCreateDescriptorPool(int, void *, void *, int *p)
{
    if (fail())
        return -1;
    *p = ++objects;
    return 0;
}
bool fg_pass(int, int p, const int *, int, int shader)
{
    assert(shader == (p == 9 ? 14 : p));
    ++builds;
    if (builds == refuseAt)
        ++heapRefused;
    if (builds == fullAt)
        ++arenaFull;
    tail -= tailCost;
    for (int *a : {g_fg_dsl, g_fg_playout, g_fg_pipe})
    {
        if (fail())
            return false;
        a[p] = ++objects;
    }
    return true;
}
int vkAllocateDescriptorSets(int, VkDescriptorSetAllocateInfo *a, int *s)
{
    if (fail())
        return -1;
    *s = *a->pSetLayouts;
    return 0;
}
struct fg_writer
{
    int n;
    void begin(int s)
    {
        assert(s);
        n = 0;
    }
    void image(int, int, int = 0) { ++n; }
    void buffer(int, uint64_t) { ++n; }
    void commit(int) { assert(n == 3 || n == 4 || n == 8); }
};
void destroy(int, int, void *) { assert(objects-- > 0); }
#define vkDestroyDescriptorPool destroy
#define vkDestroyPipeline destroy
#define vkDestroyPipelineLayout destroy
#define vkDestroyDescriptorSetLayout destroy
void vmaDestroyPool(int, int) { --objects; }
void vmaDestroyBuffer(int, int b, int)
{
    assert(b != 123);
    --objects;
}
constexpr unsigned F4T_STACK_NEED = 1024, F4T_HOLD_BUDGET = 1024;
unsigned room = F4T_STACK_NEED;
size_t lsfg_heap_room(size_t *t, int *)
{
    if (t)
        *t = tail;
    return room;
}
void lsfg_heap_hold_stats(unsigned long long *r, size_t *, size_t *) { *r = heapRefused; }
void lsfg_heap_arena_stats(size_t *, size_t *, size_t *, size_t *, unsigned long long *, unsigned long long *f)
{
    *f = arenaFull;
}
void lsfg_heap_hold(int, int) {}
void lsfg_heap_scope(int) {}
std::vector<std::string> logs;
__attribute__((format(printf, 1, 2))) void f4s_log(const char *f, ...)
{
    char s[1000];
    va_list a;
    va_start(a, f);
    const int n = vsnprintf(s, sizeof(s), f, a);
    va_end(a);
    assert(n > 0 && n < (int)sizeof(s));
    logs.push_back(s);
}
void f4t_heap_line(const char *what) { logs.push_back(what); }
int logged(const char *part)
{
    int n = 0;
    for (auto &s : logs)
        n += s.find(part) != std::string::npos;
    return n;
}
struct fg_push
{
    uint32_t seq, stale, hud_mask, ntimes, half_, rw, rh;
    float t, t0;
};
uint64_t base = 0xfbdd080000ull, g_mv_calls, g_mv_cuts;
uint32_t g_mv_ui_words[8], g_f4q_gw[8], *g_chain_marker;
int g_f4q_gsrc;
struct
{
    bool on, steps;
    uint32_t scratch[1];
} g_f4s_rec;
bool mv_snapshot(void *w, void *)
{
    memset(w, 1, 96);
    return snapshotOk;
}
namespace slots
{
bool replay;
unsigned appliedWidth;
static bool fg_use_early(const uint32_t [3][8], uint64_t, bool);
static bool fg_gen_size(uint64_t, fg_push &);
}
bool fg_use_early(const uint32_t words[3][8], uint64_t seq, bool guard)
{
    return slots::replay ? slots::fg_use_early(words, seq, guard) : early;
}
bool mvfg_uimask_can() { return mapped; }
bool dcbp_is_ui_tsharp(void *) { return true; }
uint64_t uim_base(void *) { return base; }
bool sequenceOk = true;
bool fg_gen_size(uint64_t seq, fg_push &p)
{
    if (slots::replay)
        return slots::fg_gen_size(seq, p);
    if (!sequenceOk)
        return false;
    p.rw = 1920;
    p.rh = 1080;
    return true;
}
std::vector<int> trace;
void mvfg_uimask_check(int, uint64_t, int, bool, bool) { trace.push_back(72); }
void mvfg_uimask_pass(int, uint64_t s)
{
    assert(!completed || s == g_f4t.last_seq);
    trace.push_back(11);
}
void fg_dispatch(int, int p, int, fg_push pc, unsigned w, unsigned h)
{
    if (!p)
        assert(w <= FG_RW && h <= FG_RH && 24ull * w * h <= F4WG_SNAP);
    if (p == 9 && pc.half_ == 3)
        assert(w == 1920 && h == 1080);
    if (p == 9 && pc.half_ == 4)
        slots::appliedWidth = w;
    assert(!completed || pc.seq == g_f4t.last_seq);
    trace.push_back(10 * p + pc.half_);
}
struct Backend
{
    unsigned frames = 0;
    bool wasHdr = false;
    void DietReset() { frames = 0; }
    unsigned RecordDietShared(int) { return ++frames; }
    bool RecordDietGeneration(int, int)
    {
        trace.push_back(31);
        return true;
    }
    template <class Mark> bool record(int, uint64_t, float, bool hdr, bool reset, bool skip, Mark, unsigned)
    {
        wasHdr = hdr;
        if (reset)
            frames = 0;
        ++frames;
        if (skip || frames < 3)
            return false;
        trace.push_back(40);
        return true;
    }
} backend, *g_backend = &backend, *lsfg4_chain;
void f4s_mark(int, int, bool);
#include "../f4w_guard.inc"
bool marker_reached(uint64_t) { return completed; }
bool f4o_plain_block(int, uint64_t, unsigned) { return false; }
void f4q_diet_begin(uint64_t) {}
void f4q_diet_end(int, uint64_t) { trace.push_back(99); }
void f4s_mark(int, int, bool) {}
unsigned f4t_target(bool hdr, bool, bool) { return hdr; }
bool f4t_reset_due(uint64_t s, uint64_t last, bool ok, unsigned t, unsigned prior)
{
    return s != last + 1 || !ok || t != prior;
}
void lh_words(int, unsigned, uint32_t *) {}
void ps5vk_ps5_set_raw_view(int, uint32_t *) {}
void f4t_slots_take(unsigned) {}
void f4t_slots_give() { trace.push_back(88); }
unsigned prefixWords = 32;
unsigned ps5vk_ps5_build_inline(int, uint32_t *, unsigned, void *, int, uint32_t *, int) { return prefixWords; }
#include "hook.inc"
#include "minute.inc"
namespace guard_timing
{
constexpr unsigned F4S_TS_SLOTS = 9;
#include "bg.inc"
double f4s_avg(double sum, unsigned n) { return n ? sum / n : 0; }
double f4s_p95(const float *, unsigned) { return 0; }
#include "bg_line.inc"
void check()
{
    f4s_bg G = {};
    struct { int gen, steps; } b{F4S_GEN_LSFG_LIVE, 7};
    const bool cok = true;
    const double fm = 0.4;
    const uint64_t m = 40000, c = 210000;
    uint64_t t[] = {0, m, c, 230000, 150000, 160000, 190000};
    const auto harvest = [&]() {
#include "harvest.inc"
    };
    auto ready = g_f4wg_ready;
    g_f4wg_ready = true;
    f4t_bg_line(G, 60);
    assert(logged("guard (no valid samples)") == 1);
    harvest();
    t[5] = 200000; // out of order
    harvest();
    t[5] = 160000;
    b.steps = 3; // incomplete
    harvest();
    f4t_bg_line(G, 60);
    assert(logged("guard (p7 0.10, p9 0.30, p11 0.20) n=1") == 1);
    g_f4wg_ready = false;
    f4t_bg_line(G, 60);
    assert(logs.back().find("guard") == std::string::npos);
    g_f4wg_ready = ready;
    logs.clear();
}
} // namespace guard_timing
// The end of the production f4t_build: what happens to its crash marker around
// the guard's compiles, and when the chain did not come up.
namespace tail_of_build
{
#define F4T_BUILDING "/data/ps5-fg-f4t-building"
bool marker, markerInInit;
int inits;
int rmdir(const char *p)
{
    assert(!strcmp(p, F4T_BUILDING) && marker);
    marker = false;
    return 0;
}
int unlink(const char *) { assert(false); return -1; }
void f4wg_init()
{
    ++inits;
    markerInInit = marker;
    ::f4wg_init();
    assert(marker); // still there after the last compile
}
void f4t_views() { assert(marker); }
bool mv_plausible(uint64_t) { return false; }
void es_install() { assert(false); }
const char *f4t_instead() { return "real frames only"; }
double f4s_mib(uint64_t v) { return v / 1048576.; }
uint64_t activeWord;
#define MV_ACTIVE_ADDR ((uintptr_t)&activeWord)
#define MV_VT_FALLBACK 1
struct
{
    uint64_t used[2];
} g_f4o;
struct
{
    int build;
    uint64_t last_seq;
    unsigned first_said;
    bool ms, offered, leak, no_room;
} g_f4t;
#include "marker.inc"
void finish(bool placed)
{
    const std::string err;
    const uint64_t ms = 0, k0 = 0, k2 = 0;
#include "tail.inc"
void check(bool on, bool ready)
{
    enabled = on;
    marker = true;
    markerInInit = false;
    inits = 0;
    finish(true);
    assert(inits == 1 && markerInInit && !marker && g_f4t.build == 1 && f4wg_ready() == ready);
}
void unplaced()
{
    marker = true;
    inits = 0;
    g_f4t.build = -1;
    finish(false);
    assert(!inits && !marker && g_f4t.build == -1);
}
}
// Exercise the actual slot validation independently from the recorder traces.
namespace slots
{
uint64_t g_fg_slot_seq[3], g_es_inserted[3], g_fg_size_holds;
bool g_fg_early_ready[3];
unsigned g_fg_src_w[3], g_fg_src_h[3], g_fg_slot_w[3], g_fg_slot_h[3];
uint32_t g_fg_early_views[3][3][8];
void fg_set_size(fg_push &p, unsigned w, unsigned h) { p.rw = w; p.rh = h; }
#include "sequence.inc"
bool g_fg_ready;
bool es_early(uint64_t) { return true; }
#include "early.inc"
void live_switch()
{
    replay = true;
    logs.clear();
    uint64_t frame = 100;
    auto capture = [&](bool fits)
    {
        const unsigned sl = frame % 3;
        const auto previous = g_fg_slot_seq[sl];
        trace.clear();
        g_fg_early_ready[sl] = false; // worker invalidates before recording
        assert(es_record(0, frame) == fits);
        if (fits)
        {
            assert(trace == std::vector<int>({0, 0}));
            assert(g_fg_slot_seq[sl] == frame && g_fg_slot_w[sl] == width && g_fg_slot_h[sl] == height);
            g_fg_early_ready[sl] = true;
        }
        else
            assert(trace.empty() && g_fg_slot_seq[sl] == previous && !g_fg_early_ready[sl]);
        trace.clear();
        f4wg_record(0, frame - 1, true, false, false, false, false);
        if (fits)
            g_es_inserted[sl] = frame;
        else
            assert(trace.empty() && !f4wg_history.valid && !g_fg_size_blocked);
        ++frame;
    };
    for (int i = 0; i < 35; ++i)
        capture(false);
    assert(!f4wg_tally.applied && f4wg_tally.rejected == 35 && f4wg_tally.why[F4WG_WHY_SIZE] == 35);
    assert(logged("first 30 eligible") == 1);
    for (unsigned w : {1920u, 1280u})
    {
        width = w;
        height = w * 9 / 16;
        const auto before = f4wg_tally.applied;
        for (int i = 0; i < 4; ++i)
            capture(true);
        assert(f4wg_tally.applied > before && appliedWidth == width && logged("first block applied") == 1);
    }
    const auto applied = f4wg_tally.applied;
    width = 2560;
    height = 1440;
    for (int i = 0; i < 3; ++i)
        capture(false);
    assert(f4wg_tally.applied == applied && f4wg_tally.why[F4WG_WHY_SIZE] == 38);
    width = 1920;
    height = 1080;
    replay = false;
    g_fg_guard_blocks = 0;
}
void check()
{
    fg_push pc = {};
    uint32_t words[3][8] = {};
    for (unsigned f = 1; f <= 9; ++f)
    {
        unsigned slot = f % 3;
        g_fg_slot_seq[slot] = f;
        g_fg_early_ready[slot] = true;
        g_fg_src_w[slot] = g_fg_slot_w[slot] = 1920;
        g_fg_src_h[slot] = g_fg_slot_h[slot] = 1080;
        assert(fg_early_matches(words,f-1,1920,1080));
        assert(!fg_early_matches(words,f-1,1280,720));
        assert(!slots::fg_gen_size(f,pc)); // predictive until actually inserted
        g_es_inserted[slot] = f;
        assert(slots::fg_gen_size(f,pc) == (f > 1));
        if (f >= 3) assert(slots::fg_gen_size(f-1,pc)); // B and A still resident
    }
    g_es_inserted[2] = 5;
    assert(!slots::fg_gen_size(9,pc));
}
}
int main(int argc, char **argv)
{
    guard_timing::check();
    slots::check();
    static_assert(F4WG_BYTES == 64855040 && F4WG_TAIL == 16777216);
    f4wg_init();
    assert(!step && !objects && !bytes && !builds && !f4wg_ready());
    assert(strstr(f4wg_status(false, false), "inactive in F4W"));
    enabled = true;
    if (argc == 2 && !strcmp(argv[1], "--zero-launch"))
    {
        width = height = 0;
        f4wg_init();
        assert(f4wg_ready() && bytes == F4WG_BYTES && builds == 4);
        puts("F4W zero-size launch passed");
        return 0;
    }
    auto fallback = []()
    {
        f4wg_init();
        assert(!objects && !f4wg_ready() && g_fg_store_ready && g_fg_tags == 123 && g_fg_owned_buf_n == 1 &&
               g_alloc_pool == 17);
    };
    // noguard at launch: nothing is tried, so nothing can be left behind
    noguard = true;
    logs.clear();
    fallback();
    assert(!step && !bytes && !builds && logs.size() == 1 && logged("Guard: disabled by noguard, 0 MiB allocated"));
    noguard = false;
    // a byte under the 16 MiB chunk end: refused before the first compile
    tail = F4WG_TAIL - 1;
    logs.clear();
    fallback();
    assert(!builds && logged("(module heap chunk end below 16 MiB)") && logged("the guard build starts") == 1 &&
           logged("the guard build stopped") == 1);
    // exactly 16 MiB is enough for one, then the next compile finds less
    tail = F4WG_TAIL;
    tailCost = 1;
    fallback();
    assert(builds == 1);
    tail = 32u << 20;
    tailCost = 0;
    // a refused request or a full arena during any of the four compiles
    for (int *at : {&refuseAt, &fullAt})
        for (int i = 1; i <= 4; ++i)
        {
            builds = 0;
            *at = i;
            logs.clear();
            fallback();
            assert(builds == i && logged(at == &refuseAt ? "(module heap refused a request)" : "(compile arena full)"));
            *at = 0;
        }
    // the counter explains a compile that failed because of it
    builds = step = 0;
    refuseAt = 1;
    failures = 6; // pool, three buffers, descriptor pool, then the first layout
    logs.clear();
    fallback();
    assert(builds == 1 && logged("(module heap refused a request)"));
    refuseAt = failures = 0;
    room = 0;
    fallback();
    room = F4T_STACK_NEED;
    --big;
    fallback();
    ++big;
    --sum;
    fallback();
    ++sum;
    cap = 0;
    fallback();
    cap = F4WG_POOL;
    for (failures = 1; failures <= 21; ++failures)
    {
        step = 0;
        fallback();
    }
    failures = builds = step = 0;
    bytes = 0;
    tail_of_build::unplaced();
    tail_of_build::check(false, false);
    enabled = true;
    room = 0;
    tail_of_build::check(true, false);
    room = F4T_STACK_NEED;
    assert(!objects && !bytes && !builds && !step);
    width = 2560;
    height = 1440;
    logs.clear();
    tail_of_build::check(true, true);
    assert(logged("the guard build starts") == 1 && logged("the guard is built") == 1);
    assert(f4wg_ready() && bytes == F4WG_BYTES && builds == 4 && step == 21);
    g_fg_uim_layer_found = true;
    g_fg_uimask_reset = false;
    g_fg_uimask_on = true;
    completed = false; // the sequence numbers below are not the graph's
    slots::live_switch();
    // one reason per block, one summary at the 30th, and only while none was applied
    const auto generated = [](uint64_t s, bool r = false) { f4wg_record(0, s, true, r, false, false, false); };
    const F4wgTally none = {};
    logs.clear();
    f4wg_tally = none;
    uint64_t q = 0;
    for (; q < 5; ++q)
        generated(q, true);
    snapshotOk = false;
    for (; q < 9; ++q)
        generated(q);
    snapshotOk = true;
    early = false;
    for (; q < 15; ++q)
        generated(q);
    width = 2560;
    height = 1440;
    for (; q < 18; ++q)
        generated(q);
    width = 1920;
    height = 1080;
    early = true;
    sequenceOk = false;
    for (; q < 25; ++q)
        generated(q);
    sequenceOk = true;
    g_fg_guard_on = false;
    for (; q < 28; ++q)
        generated(q);
    g_fg_guard_on = true;
    // neither a held-back block nor one with no generated frame is eligible
    f4wg_record(0, q, true, false, true, false, false);
    f4wg_record(0, q, true, false, false, true, false);
    f4wg_record(0, q, false, true, false, false, false);
    assert(f4wg_tally.rejected == 28);
    f4wg_reject(F4WG_WHY_DCB);
    assert(logs.empty());
    f4wg_reject(F4WG_WHY_DCB);
    assert(logs.size() == 1 && logged("first 30 eligible generated blocks were all rejected (noguard 3, reset 5, "
                                      "no views 4, missing snapshot 6, render size 3, stale seq 7, tight DCB 2)"));
    for (int i = 0; i < 40; ++i)
        f4wg_reject(F4WG_WHY_DCB);
    assert(logs.size() == 1 && !g_fg_guard_blocks);
    generated(q);
    generated(q + 1);
    assert(logs.size() == 2 && g_fg_guard_blocks == 2 && f4wg_tally.applied == 2 &&
           logged("F4W Guard: first block applied (gen=LSFG 3.1 seq=28 headfix=1 uimask=0) after 70 rejected") == 1);
    logs.clear();
    f4t_minute(60);
    assert(logged("F4t: memory") == 1 && logged("guard_applied=2 guard_rejected=70") == 1);
    g_f4wg_ready = false;
    f4t_minute(60);
    assert(logged("F4t: memory") == 2 && logged("guard_applied") == 1);
    g_f4wg_ready = true;
    // an application before the 30th rejection: no summary
    f4wg_tally = none;
    logs.clear();
    generated(1);
    for (int i = 0; i < 60; ++i)
        f4wg_reject(F4WG_WHY_SEQ);
    assert(logs.size() == 1 && logged("first block applied"));
    f4wg_tally = none;
    f4wg_history = {};
    g_fg_guard_blocks = 0;
    completed = true;
    for (int v : {31, 40})
    {
        lsfg4_chain = v == 40 ? &backend : nullptr;
        g_fg_hdr = v == 40;
        uint64_t s = v * 100;
        auto frame = [&](bool skip = false)
        {
            trace.clear();
            ++g_mv_calls;
            f4t_lsfg_block(0, ++s, F4S_GEN_LSFG_LIVE, skip);
            assert(trace.back() == 99);
        };
        frame();
        frame();
        frame();
        std::vector<int> want = {v, 0, 72, 70, 71, 90, 91, 92, 94, 93, 11};
        if (g_fg_hdr)
            want.push_back(88);
        want.push_back(99);
        assert(trace == want);
        int n = g_fg_guard_blocks;
        frame(true);
        assert(n == g_fg_guard_blocks);
        frame();
        assert(trace == want);
        base = base == 0xfbdd080000ull ? 0xfbe2ae0000ull : 0xfbdd080000ull;
        frame();
        assert(f4wg_history.valid == 1);
        mapped = false;
        frame();
        assert(!f4wg_history.valid);
        mapped = true;
        prefixWords = 49000;
        n = g_fg_guard_blocks;
        const auto tight = f4wg_tally.why[F4WG_WHY_DCB];
        frame();
        assert(g_fg_guard_blocks == n && f4wg_tally.why[F4WG_WHY_DCB] == tight + 1);
        prefixWords = 32;
        early = false;
        n = g_fg_guard_blocks;
        frame();
        early = true;
        ++g_mv_cuts;
        frame();
        g_f4q_prev_ok = false;
        completed = false;
        frame();
        assert(n == g_fg_guard_blocks);
        g_f4q_prev_ok = completed = true;
    }
    assert(f4wg_tally.applied == (uint64_t)g_fg_guard_blocks);
    puts("F4W 1440p launch, live switches, admission, heap budgets, crash marker, telemetry, 21 failure sites, LSFG 3.1 and 4.0 record hooks passed");
}
