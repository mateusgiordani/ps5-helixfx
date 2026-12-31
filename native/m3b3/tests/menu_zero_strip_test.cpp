// SPDX-License-Identifier: GPL-3.0-only
/* Host test of the opt-in overlay sizes and the native tab's module half: the console code itself (menu.inc's memory,
 * strip, copy and commit functions, cut out by the runner into menu_cut.inc, and hxtab_menu.inc) with a fake driver
 * allocator, fake switches and a real tiled frame. */
#include <immintrin.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <set>
#include <string>
#include <vector>
#define G6_FSR4_F4 1
#define G6_FSR4_FG 1
#define G6_FSR4_LSFG 1
#define G6_HELIXSR_BYOF 1
#define G6_HELIXSR_K_BYOF 1
#include "menu_draw.h"
#include "menu_zero_strip.h"
#include "fsr4/ab_compare.h"

static unsigned long checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { printf("FAIL line %d %s: ", __LINE__, #c); printf(__VA_ARGS__); puts(""); exit(1); } } while (0)

/* ---- the module around the cut code ---- */
static uint64_t g_now = 1000;
static uint64_t tsc() { return g_now; }
#define TSC_NS(a, b) ((uint64_t)((b) - (a)))
#define NS_TO_TSC(n) ((uint64_t)(n))
static void flog(const char *, const char *fmt, ...) { char b[1024]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap); }
static std::set<std::string> g_flags;
static int g_flag_reads;
static bool flag_on(const char *n) { g_flag_reads++; return g_flags.count(n) != 0; }
static void (*g_loader)(void); /* runs while bring-up waits */
static int g_sleeps;
#define usleep test_usleep
static void test_usleep(unsigned) { g_sleeps++; if (g_loader) g_loader(); }
#define aligned_alloc test_aligned_alloc
static int g_heap_allocs; static size_t g_heap_bytes; static bool g_heap_fail; static std::vector<void *> g_heap;
static void *test_aligned_alloc(size_t a, size_t n)
{
    CHECK(n % a == 0, "aligned_alloc's size");
    if (g_heap_fail) return nullptr;
    void *p = nullptr;
    if (posix_memalign(&p, a, n)) return nullptr;
    g_heap_allocs++, g_heap_bytes = n, g_heap.push_back(p);
    return p;
}

enum { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO = 12, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT = 0x20, VMA_MEMORY_USAGE_CPU_TO_GPU = 3,
       VMA_ALLOCATION_CREATE_MAPPED_BIT = 4, VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT = 1 };
enum VkResult { VK_SUCCESS = 0, VK_ERROR_OUT_OF_DEVICE_MEMORY = -2, VK_ERROR_UNKNOWN = -13 };
struct VkBufferCreateInfo { int sType; uint64_t size; int usage; };
struct VmaAllocationCreateInfo { int usage, flags; };
struct VmaAllocationInfo { void *pMappedData; };
typedef void *VkBuffer; typedef void *VmaAllocation; typedef void *VmaAllocator;
#define VK_NULL_HANDLE nullptr
static struct { int mode /* 0 ok, 1 no memory, 2 made but not mapped */, creates, destroys, flags; size_t bytes; void *live; } g_vma;
static VkResult vmaCreateBuffer(VmaAllocator, const VkBufferCreateInfo *b, const VmaAllocationCreateInfo *a, VkBuffer *buf,
                                VmaAllocation *al, VmaAllocationInfo *info)
{
    g_vma.creates++, g_vma.bytes = b->size, g_vma.flags = a->flags;
    if (g_vma.mode == 1) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    CHECK(!g_vma.live, "two overlays at once");
    CHECK(!posix_memalign(&g_vma.live, 64, b->size), "memory");
    *buf = *al = g_vma.live;
    info->pMappedData = g_vma.mode == 2 ? nullptr : g_vma.live;
    return VK_SUCCESS;
}
static void vmaDestroyBuffer(VmaAllocator, VkBuffer b, VmaAllocation a)
{
    CHECK(b && b == a && b == g_vma.live, "destroys what it made");
    CHECK(!g_heap_allocs, "before the heap is asked");
    free(b), g_vma.live = nullptr, g_vma.destroys++;
}

static volatile int g_ival[IT_COUNT] = {};
static volatile bool g_menu_open = false;
static int g_mzs = MZS_BASE;
static int menu_mode() { return __atomic_load_n(&g_mzs, __ATOMIC_ACQUIRE); }
static bool g_mk_mask, g_mzs_retry;
static mk_state g_mk;
#if G6_HX_FAST
static int fast_mask = 1;
static int hx_fast_input_mask() { return fast_mask; }
#endif
static volatile uint32_t g_menu_values = 0, g_menu_change = 1;
static uint32_t g_menu_values_applied = 0;
static bool g_menu_own_block = false, g_own = true;
static bool f4_menu_own_block(void) { return g_own; }
static char g_note[2][40];
static volatile uint64_t g_note_t0 = 0, g_note_ns = 0;
static volatile uint32_t g_note_seq = 0;
static volatile uint64_t g_menu_last_show = 0, g_menu_pick_t = 0;
static bool g_hdr = false;
static bool menu_hdr_now(void) { return g_hdr; }
static bool g_shot_clean; static bool f4v_wants_copy(void) { return true; }
static uint64_t g_flush_ns, g_ntcopy_ns, g_copies;
#define MENU_FRAME_BYTES (3840ull * 2176ull * 4ull)
static void ps5vk_flush_cpu_cache_nofence(const void *, size_t) {}
static int g_plain;
static void frame_copy(void *d, const void *s, size_t n, bool) { memcpy(d, s, n); g_plain++; }
static void stats_sample(md_stats_view &v)
{
    v.real_fps = 40, v.total_fps = 120, v.cpu_c = 63, v.cpu_pct = 47, v.gpu_c = 71, v.gpu_mhz = 2230, v.fan_pct = 38, v.power_w = 212;
}
static void mpad_lock(void) {}
static void mpad_unlock(void) {}
static uint64_t g_ups_press_t; static int g_f4fg_last_on = 1, g_render_size, g_render_top_shown = 0, g_out_pick, menu_k_shown = -1;
static uint32_t g_output_generation; static bool g_f4q_step_fail, g_ab_pick; static ab_compare g_ab;
static md_vp g_vp;
static bool menu_lsfg4_available = true, g_lsfg = true, g_k = true, g_grey_render = false;
static bool f4t_offered(void) { return g_lsfg; }
static bool menu_k_allowed(int u) { return g_k || (u != UPS_HELIXSR_K && u != UPS_HELIXSR_K_HYBRID); }
static void mp_apply(int) {}
static bool offer_ls1 = true;
static void menu_refresh(void) /* the tab's rows on two pages, as md_build_pages would show them */
{
    static const int ids[] = {IT_UPSCALER, IT_RENDER, IT_OUTPUT, IT_HXK_FINISH, IT_F4FG, IT_GEN, IT_MODE, IT_RCAS, IT_COLOR, IT_F4TAA, IT_ULKEEP,
#if G6_HX_FAST
        IT_HXE_FINISH,
#endif
#if G6_HX_DF
        IT_HX_DF,
#endif
    };
    static const int n[] = {MD_UPS_PICK, 3, 2, 7, 2, GEN_COUNT, 6, 4, 4, 2, 2, 7, 4};
    int at[2] = {}, k = 0;
    for (int id : ids)
    {
        const int side = k & 1, page = side ? 4 : 0, i = at[side]++;
        g_md_rowid[page][i] = id;
        g_md_rows[page][i] = MD_IT[id];
        g_md_rows[page][i].nvals = n[k++];
        if (!offer_ls1 && (id == IT_HXK_FINISH
#if G6_HX_FAST
                           || id == IT_HXE_FINISH
#endif
                          ))
            g_md_rows[page][i].nvals = MD_FIN_LS1;
        g_md_rows[page][i].greyed = id == IT_RENDER && g_grey_render;
    }
    g_md_rcount[0] = at[0], g_md_rcount[4] = at[1];
    g_menu_change = g_menu_change + 1;
}
#include "menu_cut.inc"
/* menu_input's last part, from the pressed button to the commit, as a tab-off build compiles it */
#pragma push_macro("G6_NATIVE_TAB")
#undef G6_NATIVE_TAB
#define G6_NATIVE_TAB 0
static void pick_tab_off(int page, int s, uint32_t pressed, uint64_t now)
{
    const md_item *items = g_md_rows[page];
    const int id = g_md_rowid[page][s];
#include "menu_pick.inc"
#pragma pop_macro("G6_NATIVE_TAB")

static void reset()
{
    free(g_vma.live);
    for (void *p : g_heap) free(p);
    g_heap.clear();
    g_vma = {}, g_heap_allocs = 0, g_heap_bytes = 0, g_heap_fail = false, g_flags.clear(), g_loader = nullptr, g_sleeps = 0;
    g_own = true, g_mzs = MZS_BASE, g_mmem_ready = g_mmem_vma_done = false, g_malloc_failed = false;
    g_mpic = g_spic = g_bpic = g_tpic = menu_pic{nullptr, {}, {}, {}, -1, -1, {}};
    g_hxs = hxs_mailbox HXS_INIT, g_hxs_on = false;
    g_menu_open = false, g_note_t0 = 0, g_menu_last_layers = 0x55;
    for (int i = 0; i < IT_COUNT; i++) g_ival[i] = 0;
    g_render_size = g_out_pick = 0, g_f4fg_last_on = 1;
}
static VmaAllocator const ALLOC = (void *)1;
/* menu_thread's rule: the heap, once, only when bring-up got nothing and something wants drawing */
static bool heap_fallback()
{
    if (g_mmem_ready || !g_mmem_vma_done || g_malloc_failed) return false;
    if (!g_menu_open && !menu_stats_on() && !menu_note_on()) return false;
    if (menu_alloc()) return true;
    g_malloc_failed = true;
    return false;
}
static void say_ready() { if (g_hxs.self) g_hxs.grant = HXS_G_READY; }
static void say_no() { if (g_hxs.self) g_hxs.reason = 3, g_hxs.grant = HXS_G_REFUSED; }

static void t_policy()
{
    CHECK(mzs_bytes(MZS_ZERO, 5) == 0 && mzs_bytes(MZS_STRIP, 5) == 1179712 && mzs_bytes(MZS_BASE, 5) == 5, "bytes");
    CHECK(MENU_MEM_BYTES == 18088000u, "this tree's overlay");
    CHECK(MENU_MEM_BYTES - mzs_bytes(MZS_STRIP, 0) == 16908288u, "the strip saves 16.125 MiB");
    CHECK(MENU_MEM_BYTES - mzs_bytes(MZS_ZERO, 0) == 18088000u, "ZERO savings");
    for (int m = 0; m < 32; m++)
    {
        const bool nat = m & 1, zero = m & 2, strip = m & 4, own = m & 8, ready = m & 16;
        const int want = nat && own && ready ? (zero ? MZS_ZERO : strip ? MZS_STRIP : MZS_BASE) : MZS_BASE;
        CHECK(mzs_pick(nat, zero, strip, own, ready) == want, "case %d", m);
    }
}
static void t_alloc()
{
    /* the default: the same request as before, no wait, the mailbox closed */
    for (int own = 0; own < 2; own++)
    {
        reset(), g_own = own;
        menu_alloc_vma(ALLOC);
        CHECK(g_vma.creates == 1 && g_vma.bytes == 18088000u && !g_vma.destroys && !g_sleeps && !g_hxs.self && !g_hxs_on, "default");
        CHECK(g_vma.flags == (VMA_ALLOCATION_CREATE_MAPPED_BIT | (own ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : 0)), "flags");
        CHECK(g_menu_own_block == (own != 0) && g_mzs == MZS_BASE && g_mpic.cv && !g_tpic.cv && g_mmem_ready && g_mmem_vma_done, "base");
        CHECK((uint8_t *)g_bpic.alpha[1] + BANNER_ALPHA_BYTES <= (uint8_t *)g_vma.live + g_vma.bytes, "carved inside");
    }
    /* the sizes' switches alone do nothing */
    reset(), g_flags = {"menu-zero", "menu-strip"}, g_loader = say_ready;
    menu_alloc_vma(ALLOC);
    CHECK(g_vma.bytes == 18088000u && g_mzs == MZS_BASE && !g_sleeps && !g_hxs.self, "without native-tab");
    /* native-tab alone: findable, no wait */
    reset(), g_flags = {"native-tab"};
    menu_alloc_vma(ALLOC);
    CHECK(g_vma.bytes == 18088000u && !g_sleeps && hxs_header_ok(&g_hxs, (uint64_t)(uintptr_t)&g_hxs) && g_hxs.decision == 1, "opened");

    struct { const char *flag; int mode; size_t bytes; } T[] = {{"menu-zero", MZS_ZERO, 0}, {"menu-strip", MZS_STRIP, 1179712}};
    for (auto &t : T)
    {
        /* READY: the smaller overlay, and post_rcas keeps its own block */
        reset(), g_flags = {"native-tab", t.flag}, g_loader = say_ready;
        menu_alloc_vma(ALLOC);
        CHECK(g_mzs == t.mode && g_menu_own_block && g_vma.creates == (t.bytes ? 1 : 0) && g_vma.bytes == t.bytes, "%s", t.flag);
        CHECK(g_hxs.decision == 1u + (uint32_t)t.mode && g_mmem_vma_done && !g_mpic.cv && !g_spic.cv, "%s", t.flag);
        if (t.bytes)
            CHECK((g_vma.flags & VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT) && (uint8_t *)g_tpic.alpha[1] + MZS_ALPHA_BYTES <= (uint8_t *)g_vma.live + t.bytes, "carved inside");
        g_ival[IT_OVERLAY] = OVL_STATS, g_note_ns = ~0ull, g_note_t0 = 1;
        CHECK(!heap_fallback() && !g_heap_allocs, "%s: the heap is not asked", t.flag);
        CHECK(menu_stats_on() == (t.mode == MZS_STRIP) && menu_note_on() == (t.mode == MZS_STRIP), "%s", t.flag);
        /* no answer in 2 s, or a refusal at once: the whole overlay */
        for (int k = 0; k < 2; k++)
        {
            reset(), g_flags = {"native-tab", t.flag}, g_loader = k ? say_no : nullptr;
            menu_alloc_vma(ALLOC);
            CHECK(g_mzs == MZS_BASE && g_vma.bytes == 18088000u && g_mpic.cv && g_mmem_ready && g_sleeps == (k ? 1 : 200), "%s: control is kept (%d)", t.flag, g_sleeps);
        }
        /* a launch whose generator needs the shared block: as always, no wait */
        reset(), g_flags = {"native-tab", t.flag}, g_loader = say_ready, g_own = false;
        menu_alloc_vma(ALLOC);
        CHECK(g_mzs == MZS_BASE && g_vma.bytes == 18088000u && !g_sleeps && !g_menu_own_block &&
              !(g_vma.flags & VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT), "%s: FSR3 / LSFG", t.flag);
    }
    reset(), g_flags = {"native-tab", "menu-strip", "menu-zero"}, g_loader = say_ready;
    menu_alloc_vma(ALLOC);
    CHECK(g_mzs == MZS_ZERO, "zero wins");

    /* the driver has none, or gives one that is not mapped: given back, then the heap, once */
    for (int strip = 0; strip < 2; strip++)
        for (int mode = 1; mode <= 3; mode++)
            for (int heap = 0; heap < 2; heap++)
            {
                reset(), g_vma.mode = mode == 3 ? 0 : mode, g_heap_fail = !heap;
                if (strip) g_flags = {"native-tab", "menu-strip"}, g_loader = say_ready;
                menu_alloc_vma(mode == 3 ? nullptr : ALLOC);
                const size_t bytes = strip ? 1179712u : 18088000u;
                CHECK(!g_mmem_ready && g_mmem_vma_done && !g_vma.live && g_vma.creates == (mode == 3 ? 0 : 1) && g_vma.destroys == (mode == 2), "strip %d mode %d", strip, mode);
                CHECK(!heap_fallback(), "nothing to draw: no memory yet");
                g_ival[IT_OVERLAY] = OVL_STATS;
                CHECK(heap_fallback() == (heap != 0) && g_heap_allocs == heap && (!heap || g_heap_bytes == bytes), "the heap");
                CHECK(!heap_fallback() && g_heap_allocs == heap, "once");
                CHECK(g_mmem_ready == (heap != 0) && (strip ? g_tpic.cv : g_mpic.cv) == (heap ? (uint16_t *)g_heap[0] : nullptr), "carved");
            }
    for (auto &t : T)
    {
        reset(), g_flags = {"native-tab", t.flag}, g_loader = say_ready;
        g_menu_open = g_mk_mask = true;
        menu_alloc_vma(ALLOC);
        CHECK(!g_menu_open && !g_mk_mask, "shrink closes the software menu");
        g_loader = nullptr;
        g_hxs.grant = HXS_G_NONE;
        g_heap_fail = true;
        menu_overlay_restore();
        CHECK(g_mzs == t.mode && g_hxs.decision != 1 && !g_mpic.cv, "low memory delays acknowledgement");
        CHECK(!strcmp(g_note[0], "MENU LOW MEMORY"), "low memory diagnostic");
        if (t.mode == MZS_STRIP)
        {
            for (int i = 0; i < 2; ++i) { g_now += 1000000000ull; menu_overlay_restore(); }
            g_heap_fail = false;
            g_now += 1000000000ull;
            menu_overlay_restore();
            CHECK(g_mzs == MZS_STRIP && !g_mpic.cv, "automatic retries bounded");
            g_mzs_retry = true;
            g_now -= 1000000000ull;
        }
        g_heap_fail = false;
        menu_overlay_restore();
        CHECK(g_mzs == t.mode, "retry throttled");
        g_now += 1000000000ull;
        menu_overlay_restore();
        CHECK(g_mzs == MZS_BASE && g_hxs.decision == 1 && g_mpic.cv, "lost READY restored");
    }
    /* the tab taken back: the software menu again */
    reset(), g_flags = {"native-tab", "menu-zero"}, g_loader = say_ready;
    menu_alloc_vma(ALLOC);
    g_loader = nullptr, menu_overlay_restore();
    CHECK(g_mzs == MZS_ZERO, "still READY");
    g_hxs.grant = HXS_G_REVOKED, menu_overlay_restore();
    g_menu_open = true;
    CHECK(g_mzs == MZS_BASE && g_mmem_ready && g_heap_bytes == 18088000u && g_mpic.cv && !g_vma.creates, "restored");
}

static void t_frames()
{
    reset();
    const size_t n = MENU_FRAME_BYTES / 4;
    uint32_t *src = (uint32_t *)test_aligned_alloc(64, MENU_FRAME_BYTES), *dst = (uint32_t *)test_aligned_alloc(64, MENU_FRAME_BYTES);
    std::vector<void *> own;
    own.swap(g_heap);
    uint32_t x = 1;
    for (size_t i = 0; i < n; i++) x = x * 1664525u + 1013904223u, src[i] = x;
    const auto shown = [&](bool hdr) { g_hdr = hdr, memset(dst, 0xA5, MENU_FRAME_BYTES), menu_frame_copy(dst, src, MENU_FRAME_BYTES, false); };
    /* ZERO: always the plain copy, no layer, whatever is switched on */
    reset(), g_flags = {"native-tab", "menu-zero"}, g_loader = say_ready;
    menu_alloc_vma(ALLOC);
    g_ival[IT_OVERLAY] = OVL_BOTH, g_note_ns = ~0ull, g_note_t0 = 1;
    for (int hdr = 0; hdr < 2; hdr++)
    {
        g_plain = 0, shown(hdr);
        CHECK(g_menu_last_layers == 0 && g_plain == 1 && !memcmp(src, dst, MENU_FRAME_BYTES), "zero");
    }
    /* STRIP: only the strip's texels change, by the tiles' own sums */
    reset(), g_flags = {"native-tab", "menu-strip"}, g_loader = say_ready;
    menu_alloc_vma(ALLOC);
    shown(false);
    CHECK(g_menu_last_layers == 0 && !memcmp(src, dst, MENU_FRAME_BYTES), "strip, nothing on");
    g_ival[IT_OVERLAY] = OVL_STATS;
    shown(false);
    CHECK(g_menu_last_layers == 0 && !memcmp(src, dst, MENU_FRAME_BYTES), "strip, not drawn yet");
    for (int k = 0; k < 4; k++)
    {
        const bool note = k & 1, hdr = k & 2;
        g_hdr = hdr;
        if (note) strcpy(g_note[0], "APPLYING CHANGES"), strcpy(g_note[1], "A SHORT HITCH"), g_note_seq = g_note_seq + 1, g_note_ns = ~0ull, g_note_t0 = 1;
        else g_note_t0 = 0;
        const uint64_t was = g_srenders;
        menu_strip_draw(menu_stats_on(), menu_note_on(), hdr);
        menu_strip_draw(menu_stats_on(), menu_note_on(), hdr);
        CHECK(g_srenders == was + 1, "drawn once");
        shown(hdr);
        CHECK(g_menu_last_layers == (note ? 4u : 2u) && g_tpic.reading == -1, "its layer");
        const int f = g_tpic.front;
        /* the reference: the same picture as one padded tile layer through md_copy_frame */
        const uint32_t tw = 9, th = 1;
        uint32_t *cm = nullptr; uint8_t *am = nullptr;
        CHECK(!posix_memalign((void **)&cm, 64, tw * th * MD_TILE_TEXELS * 4u) && !posix_memalign((void **)&am, 64, tw * th * MD_TILE_TEXELS), "memory");
        memset(cm, 0, tw * th * MD_TILE_TEXELS * 4u), memset(am, 0, tw * th * MD_TILE_TEXELS);
        size_t covered = 0;
        for (uint32_t yy = 0; yy < MZS_H; yy++)
            for (uint32_t xx = 0; xx < MZS_W; xx++)
            {
                const uint32_t to = md_tile_index(xx + MZS_X % 128, yy + MZS_Y, tw);
                cm[to] = g_tpic.col[f][yy * MZS_W + xx], am[to] = g_tpic.alpha[f][yy * MZS_W + xx];
                covered += hdr ? am[to] != 0 : cm[to] != 0;
            }
        uint32_t *ref = nullptr;
        CHECK(!posix_memalign((void **)&ref, 64, MENU_FRAME_BYTES), "memory");
        const md_layer l = {MZS_X / 128, MZS_Y / 128, tw, th, cm, am, hdr};
        md_copy_frame(ref, src, MENU_FRAME_BYTES, &l, 1);
        CHECK(!memcmp(ref, dst, MENU_FRAME_BYTES), "the strip's sums are the tiles' (%d)", k);
        CHECK(covered > 2000 && covered < MZS_W * MZS_H, "text on it (%zu)", covered);
        free(ref), free(cm), free(am);
    }
    /* another format than it was drawn in, a clean screenshot, another frame size: not blended */
    shown(false);
    CHECK(g_menu_last_layers == 0 && !memcmp(src, dst, MENU_FRAME_BYTES), "the format changed");
    g_shot_clean = true, shown(true), g_shot_clean = false;
    CHECK(g_menu_last_layers == 0 && !memcmp(src, dst, MENU_FRAME_BYTES), "a clean shot");
    g_menu_last_layers = 7, menu_frame_copy(dst, src, 65536, false);
    CHECK(g_menu_last_layers == 0, "another size");
    /* the text stays inside for the widest notice and readings */
    md_stats_view v = {};
    static uint16_t cv[MZS_W * MZS_H * 4];
    v.rows = false, v.note1 = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", v.note2 = v.note1;
    g_md_y0 = 1024, g_md_y1 = 1152;
    mzs_draw(cv, v);
    CHECK(g_md_y0 == 0 && g_md_y1 == MZS_H, "band reset");
    v = {}, stats_sample(v), v.real_fps = v.total_fps = 999, v.cpu_c = v.gpu_c = 100, v.cpu_pct = v.fan_pct = 100;
    g_md_y0 = 1024, g_md_y1 = 1152;
    mzs_draw(cv, v);
    CHECK(g_md_y0 == 0 && g_md_y1 == MZS_H, "band reset");
    for (int y = 0; y < MZS_H; y++)
        CHECK(!cv[(y * MZS_W) * 4 + 3] && !cv[(y * MZS_W + MZS_W - 1) * 4 + 3], "the edge is empty");
    free(src), free(dst);
}

/* the tab <-> the menu, through hxn_poll as the worker runs it */
static uint32_t g_wrote;
static void worker() { hxn_poll(); g_now += 500000000ull; } /* menu_poll's first half */
static void write_switches() { __atomic_store_n(&g_menu_values_applied, g_menu_values, __ATOMIC_RELEASE); g_wrote++; }
struct picks /* every value a row can change */
{
    int v[IT_COUNT + 2];
    picks()
    {
        for (int i = 0; i < IT_COUNT; i++) v[i] = g_ival[i];
        v[IT_COUNT] = g_render_size, v[IT_COUNT + 1] = g_out_pick;
    }
    bool operator!=(const picks &o) const { return memcmp(v, o.v, sizeof(v)) != 0; }
};
static hxs_status edit(int row, uint32_t v)
{
    const picks was;
    const uint32_t values = g_menu_values;
    g_hxs.slot[row] = v;
    const uint32_t id = g_hxs.status.request_id;
    worker(); /* seen */
    CHECK(g_hxs.status.request_id == id, "not before it stands still");
    worker(); /* taken */
    CHECK(g_hxs.status.request_id == id + 1, "row %d value %u: taken", row, v);
    if (picks() != was) /* the worker writes only what g_menu_values says is new */
        CHECK(g_menu_values != values && g_hxs.status.result == HXS_R_PENDING, "row %d value %u: changed but not committed", row, v);
    if (g_hxs.status.result == HXS_R_PENDING)
    {
        if (g_menu_values != g_menu_values_applied)
        {
            worker();
            CHECK(g_hxs.status.result == HXS_R_PENDING, "not done before the switches are written");
        }
        write_switches();
        worker();
    }
    hxs_status s;
    CHECK(hxs_status_read(&g_hxs, &s) && s.applied_id == id + 1, "answered");
    return s;
}
/* the pad's picks on ordinary rows, tab off: the value, the worker's count, the time the menu stays open by, the rows */
static void t_pick()
{
    reset();
    g_ival[IT_GEN] = GEN_FSR3;
    menu_refresh();
    int n = 0;
    for (int id : {IT_RCAS, IT_UPSCALER, IT_HXK_FINISH, IT_RENDER, IT_OUTPUT, IT_F4FG, IT_MODE, IT_GEN, IT_COLOR})
        for (uint32_t button : {MB_RIGHT, MB_LEFT, MB_CROSS})
        {
            int page = 0, s = md_row_of(0, id);
            if (s < 0) page = 4, s = md_row_of(4, id);
            CHECK(s >= 0, "row %d", id);
            const picks was;
            const uint32_t values = g_menu_values, change = g_menu_change;
            g_now += 1000;
            pick_tab_off(page, s, button, g_now);
            CHECK(picks() != was, "row %d: the pick is in memory", id);
            CHECK(g_menu_values == values + 1, "row %d: the worker writes it", id);
            CHECK(g_menu_pick_t == g_now, "row %d: the menu stays open", id);
            CHECK(g_menu_change != change, "row %d: the rows are built again", id);
            n++;
        }
    const uint32_t values = g_menu_values;
    pick_tab_off(0, 0, MB_UP, g_now);
    CHECK(g_menu_values == values, "no pick, no write");
    printf("tab off: %d picks committed\n", n);
}
static void t_tab()
{
    reset();
    menu_refresh();
    g_ival[IT_GEN] = GEN_FSR3; /* as menu_read_values leaves it outside LOCK 60 FG */
    g_menu_values = g_menu_values_applied = 0;
    hxn_poll();
    CHECK(g_hxs.slot[0] == 0 && !g_hxs.self, "closed: not touched");
    g_flags = {"native-tab"};
    menu_alloc_vma(ALLOC);
    worker();
    CHECK(g_hxs.slot[0] == HXS_OTHER, "no READY: nothing published");
    g_hxs.grant = HXS_G_READY;
    worker();
    CHECK(g_hxs.slot[HXS_UPSCALER] == 0 && g_hxs.slot[HXS_MODE] == 0 && g_hxs.slot[HXS_GAMETAA] == 1, "published");
    CHECK(g_hxs.avail[HXS_UPSCALER] == (G6_HX_FAST ? 0xffu : 0xdfu), "upscaler availability (%#x)", g_hxs.avail[HXS_UPSCALER]);
#if G6_HX_FAST
    fast_mask = 0, worker();
    CHECK(!(g_hxs.avail[HXS_UPSCALER] & 32), "FAST needs a supported input");
    fast_mask = 1, worker();
    CHECK(g_hxs.avail[HXS_FINISH_E] == 0x7f && g_hxs.avail[HXS_DARKSPOT] == 15, "FAST and DF");
    const int order[] = {0, 1, 2, 3, 6, 4, 5};
    for (uint32_t i = 7; i-- > 0;)
    {
        auto result = edit(HXS_FINISH_E, i);
        CHECK(result.result == HXS_R_APPLIED && g_hxs.slot[HXS_FINISH_E] == i && g_ival[IT_HXE_FINISH] == order[i], "FAST finish %u", i);
    }
#else
    CHECK(!g_hxs.avail[HXS_FINISH_E] && !g_hxs.avail[HXS_DARKSPOT] && g_hxs.slot[HXS_DARKSPOT] == HXS_OTHER, "nor its finish, nor the dark-spot fix");
#endif
    CHECK(g_hxs.avail[HXS_GENERATOR] == 0x1c, "MOTION only in LOCK 60 FG (%#x)", g_hxs.avail[HXS_GENERATOR]);

    static const int ups[8] = {UPS_OFF, UPS_TAA, UPS_FSR4, UPS_FSR4FULL, UPS_HELIXSR, HXN_UPS_FAST, UPS_HELIXSR_K, UPS_HELIXSR_K_HYBRID};
    for (uint32_t v = 8; v-- > 0;)
    {
        const int was = g_ival[IT_UPSCALER];
        const hxs_status s = edit(HXS_UPSCALER, v);
        CHECK(ups[v] < 0 ? s.result == HXS_R_REFUSED && g_ival[IT_UPSCALER] == was : s.result == HXS_R_APPLIED && g_ival[IT_UPSCALER] == ups[v], "upscaler %u", v);
        CHECK(g_hxs.slot[HXS_UPSCALER] == (ups[v] < 0 ? v + 1 : v), "the tab shows it");
    }
    offer_ls1 = false;
    menu_refresh();
    worker();
    CHECK(g_hxs.avail[HXS_FINISH_K] == 0x7d, "K keeps Bilinear and drops LS1");
#if G6_HX_FAST
    CHECK(g_hxs.avail[HXS_FINISH_E] == 0x6f, "FAST keeps Bilinear and drops LS1");
#endif
    offer_ls1 = true;
    menu_refresh();
    worker();
    static const int fin[7] = {1, 6, 0, 2, 3, 4, 5};
    for (uint32_t v = 7; v-- > 0;)
        CHECK(edit(HXS_FINISH_K, v).result == HXS_R_APPLIED && g_ival[IT_HXK_FINISH] == fin[v] && g_hxs.slot[HXS_FINISH_K] == v, "K's finish %u", v);
    for (uint32_t v = 3; v-- > 0;)
        CHECK(edit(HXS_RENDER, v).result == HXS_R_APPLIED && g_render_size == (int)v, "render %u", v);
    CHECK(edit(HXS_OUTPUT, 1).result == HXS_R_APPLIED && g_out_pick == OUT_4K && g_output_generation, "4K");
    const md_item *fg = hxn_item(IT_F4FG);
    CHECK(fg, "FG row initially available");
    const_cast<md_item *>(fg)->greyed = true; // a preceding mode change greyed this row
    hxn_press(HXS_FRAMEGEN, 1, g_now);
    CHECK(!g_ival[IT_F4FG], "FG rechecked at commit");
    menu_refresh();
    CHECK(edit(HXS_FRAMEGEN, 1).result == HXS_R_APPLIED && g_ival[IT_F4FG] == 1, "frame gen");
    g_ival[IT_F4FG] = 3; /* the x4 layout: OFF and ON again keeps it */
    CHECK(edit(HXS_FRAMEGEN, 0).result == HXS_R_APPLIED && !g_ival[IT_F4FG] && edit(HXS_FRAMEGEN, 1).result == HXS_R_APPLIED && g_ival[IT_F4FG] == 3, "its layout");
    CHECK(edit(HXS_OUTPUT, 0).result == HXS_R_APPLIED && g_out_pick == OUT_1440, "1440p");
    static const int gen[5] = {GEN_MOTION, GEN_XRS, GEN_FSR3, GEN_LSFG, GEN_LSFG4};
    CHECK(edit(HXS_GENERATOR, 0).result == HXS_R_REFUSED, "MOTION outside LOCK 60 FG");
    CHECK(edit(HXS_MODE, 5).result == HXS_R_APPLIED && g_ival[IT_MODE] == MODE_LOCK60_FG && g_ival[IT_FGMULT] == 1, "LOCK 60 FG");
    for (uint32_t v = 5; v-- > 0;)
        CHECK(edit(HXS_GENERATOR, v).result == HXS_R_APPLIED && g_ival[IT_GEN] == gen[v], "generator %u", v);
    for (uint32_t v = 0; v < 5; v++)
        CHECK(edit(HXS_MODE, v).result == HXS_R_APPLIED && g_ival[IT_MODE] == (int)v && g_ival[IT_GEN] == GEN_FSR3 && g_hxs.slot[HXS_GENERATOR] == 2, "mode %u: MOTION gives way, and the tab shows it", v);
    for (uint32_t v = 4; v-- > 0;)
        CHECK(edit(HXS_SHARPNESS, v).result == HXS_R_APPLIED && g_ival[IT_RCAS] == (int)v && edit(HXS_COLOR, v).result == HXS_R_APPLIED && g_ival[IT_COLOR] == (int)v, "sharpness, color %u", v);
    for (uint32_t v = 0; v < 2; v++)
        CHECK(edit(HXS_GAMETAA, v).result == HXS_R_APPLIED && g_ival[IT_F4TAA] == 1 - (int)v && edit(HXS_KEEP, 1 - v).result == HXS_R_APPLIED && g_ival[IT_ULKEEP] == 1 - (int)v, "TAA, keep %u", v);
#if G6_HX_DF
    for (uint32_t v = 4; v-- > 0;)
        CHECK(edit(HXS_DARKSPOT, v).result == HXS_R_APPLIED && g_ival[IT_HX_DF] == (int)v, "DF %u", v);
#else
    for (uint32_t v = 0; v < 4; v++)
        CHECK(edit(HXS_DARKSPOT, v).result == HXS_R_REFUSED && g_hxs.slot[HXS_DARKSPOT] == HXS_OTHER, "dark-spot fix: not in this build");
#endif
    /* a greyed row, a missing pack, PSSR, a value from outside */
    g_grey_render = true, menu_refresh(), worker();
    CHECK(!g_hxs.avail[HXS_RENDER] && edit(HXS_RENDER, 2).result == HXS_R_REFUSED && g_render_size == 0, "greyed");
    g_grey_render = false, g_k = false, g_lsfg = false, menu_refresh(), worker();
    CHECK(g_hxs.avail[HXS_UPSCALER] == (G6_HX_FAST ? 0x3fu : 0x1fu) && g_hxs.avail[HXS_GENERATOR] == 4, "no K pack, no LSFG");
    g_ival[IT_UPSCALER] = UPS_PSSR, worker();
    CHECK(!g_hxs.avail[HXS_UPSCALER] && g_hxs.slot[HXS_UPSCALER] == HXS_OTHER, "PSSR is not the tab's");
    g_ival[IT_UPSCALER] = UPS_TAA, g_ival[IT_COLOR] = 2, g_k = g_lsfg = true, worker();
    CHECK(g_hxs.slot[HXS_UPSCALER] == 1 && g_hxs.slot[HXS_COLOR] == 2, "a change made elsewhere");
    /* two rows at once: one request, the mode first */
    const uint32_t id = g_hxs.status.request_id;
    g_hxs.slot[HXS_UPSCALER] = 4, g_hxs.slot[HXS_MODE] = 5;
    worker(), worker(), write_switches(), worker();
    CHECK(g_hxs.status.applied_id == id + 1 && g_ival[IT_UPSCALER] == UPS_HELIXSR && g_ival[IT_MODE] == MODE_LOCK60_FG, "together");
    g_hxs.grant = HXS_G_REVOKED, g_hxs.slot[HXS_COLOR] = 0, worker(), worker();
    CHECK(g_ival[IT_COLOR] == 2 && g_hxs.status.request_id == id + 1, "taken back: deaf");
}

int main(int argc, char **argv)
{
    md_init_tiling();
    if (argc > 1) /* one path alone, for the runner's check that each fails without the commit */
        return !strcmp(argv[1], "pick") ? t_pick() : t_tab(), 0;
    t_policy();
    t_alloc();
    t_frames();
    t_pick();
    t_tab();
    reset();
    printf("PASS menu_zero_strip: %lu checks (base %zu, strip %zu, zero 0 bytes)\n", checks, (size_t)MENU_MEM_BYTES, (size_t)MZS_STRIP_BYTES);
    return 0;
}
