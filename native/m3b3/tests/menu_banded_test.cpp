// SPDX-License-Identifier: GPL-3.0-only
#include <cassert>
#include <ctime>
#include <unistd.h>
#define main menu_fixture_main
#include "menu_test.cpp"
#undef main

#if G6_NATIVE_TAB
// The banded comparison always exercises BASE. The strip suite drives READY and revocation.
#include "../menu_zero_strip.h"
#include "../hxtab_sync.h"
static hxs_mailbox g_hxs = HXS_INIT;
static int g_mzs = MZS_BASE;
static int menu_mode() { return g_mzs; }
static bool g_menu_open, g_mk_mask;
static mk_state g_mk;
static void mpad_lock() {}
static void mpad_unlock() {}
static bool flag_on(const char *) { return false; }
static bool hxn_open(bool) { assert(false); return false; }
#endif

using VmaAllocator = int;
using VkBuffer = int;
using VmaAllocation = int;
using VkResult = int;
enum { VK_NULL_HANDLE, VK_ERROR_UNKNOWN, VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
       VMA_MEMORY_USAGE_CPU_TO_GPU, VMA_ALLOCATION_CREATE_MAPPED_BIT, VK_SUCCESS = 0 };
struct VkBufferCreateInfo { int type; size_t size; int usage; };
struct VmaAllocationCreateInfo { int usage, flags; };
struct VmaAllocationInfo { void *pMappedData; };
static bool g_menu_own_block, live, fail_heap;
static int mode, destroyed;
alignas(64) static unsigned char block[18088000 + 64];
static int vmaCreateBuffer(int, VkBufferCreateInfo *b, VmaAllocationCreateInfo *, int *buf, int *a, VmaAllocationInfo *info)
{
    assert(b->size == 18088000 && !live);
    if (!mode) return VK_ERROR_UNKNOWN;
    *buf = 7;
    *a = 9;
    live = true;
    if (mode == 2) info->pMappedData = block + 1;
    return VK_SUCCESS;
}
static void vmaDestroyBuffer(int, int, int);
static void *heap(size_t, size_t);
#define aligned_alloc heap
#define flog(...) ((void)0)
#include "picture.inc"
#undef aligned_alloc
#undef flog

static void vmaDestroyBuffer(int, int buf, int a)
{
    assert(live && buf == 7 && a == 9 && !g_mmem_vma_done);
    live = false;
    ++destroyed;
}
static void *heap(size_t align, size_t size)
{
    assert(!live && g_mmem_vma_done && align == 64 && size == 18088000);
    return fail_heap ? nullptr : block;
}
static void allocation()
{
    for (mode = 0; mode <= 2; ++mode)
    {
        g_mmem_vma_done = false;
        g_mmem_ready = false;
        menu_alloc_vma(1);
        assert(g_mmem_vma_done && g_mmem_ready == (mode == 2));
        if (!g_mmem_ready)
        {
            fail_heap = true;
            assert(!menu_alloc() && !g_mmem_ready);
            fail_heap = false;
            assert(menu_alloc() && g_mmem_ready);
        }
    }
    assert(destroyed == 1 && (void *)g_mpic.cv == block + 64);
    assert(g_bpic.alpha[1] + BANNER_ALPHA_BYTES <= block + 1 + MENU_MEM_BYTES);
}

alignas(64) static unsigned char scratch[MENU_CV_BYTES + 128];
static uint32_t color[MD_W * MD_H];
static uint8_t alpha[MD_W * MD_H];
static int frames, bands;
static size_t bytes;

template<class Draw>
static void compare(menu_pic &pic, int w, int h, bool hdr, int kind, Draw draw)
{
    draw(g_cv, 0, h, false);
    // SDR packs alpha in color and leaves the separate plane untouched.
    memset(alpha, 0x55, (size_t)w * h);
    md_convert(g_cv, color, alpha, hdr, w, h);
    pic.cv = (uint16_t *)(scratch + 64);
    const int old = pic.front, next = pic_back(pic);
    const size_t n = (size_t)w * h;
    memset(pic.col[next], 0x55, n * 4);
    memset(pic.alpha[next], 0x55, n);
    int rows = 0;
    pic_draw(pic, hdr, kind, w, h, [&](uint16_t *cv, int y) {
        assert(y == rows && pic_claim(pic) == old);
        draw(cv, y, MENU_BAND, true);
        assert(pic.front == old);
        pic_release(pic);
        rows += MENU_BAND;
        ++bands;
        for (int i = 0; i < 64; ++i)
            assert(scratch[i] == 0xa5 && scratch[64 + MENU_CV_BYTES + i] == 0xa5);
        assert(!memcmp(cv, g_cv + (size_t)y * w * 4, (size_t)w * MENU_BAND * 8));
    });
    assert(rows == h && pic_claim(pic) == next && pic.hdr[next] == hdr && pic.kind[next] == kind);
    assert(!memcmp(color, pic.col[next], n * 4));
    assert(!memcmp(alpha, pic.alpha[next], n));
    pic_release(pic);
    bytes += n * 5;
    ++frames;
}

static void page(int p, bool hdr, const md_state *state = nullptr)
{
    int n;
    md_page_items(p, &n);
    if (!n) fprintf(stderr, "empty page %d\n", p);
    assert(n > 0 && n <= MD_MAX_ITEMS);
    for (int i = 0; i < n; ++i)
    {
        md_view v = {};
        v.page = p, v.sel = i, v.hdr = hdr, v.real_fps = 40, v.gen_fps = 120;
        for (int j = 0; j < n; ++j)
            v.vals[j] = state ? state->v[g_md_rowid[p][j]] :
                        p == MD_VP || p == MD_VPG ? g_md_vprow[j].val :
#if G6_EXTRAS
                        p >= MD_GG && p < MD_GG + MD_GG_NPAGES ? g_md_gg_val[p][j] :
#endif
                        j % 2;
        md_snapshot snap;
        md_capture(snap, v);
        compare(g_mpic, MD_W, MD_H, hdr, 0, [&](uint16_t *cv, int y, int h, bool band) {
            if (band) md_render(cv, v, y, h, &snap);
            else md_render(cv, v);
        });
    }
}

static void suite(bool hdr)
{
#if G6_EXTRAS
    build(full_normal(true));
    md_build_tr_page(tr_page_state{});
    md_build_lk_page(lk_defaults(), lk_page_state{LK_ST_READY});
    for (int p = 0; p < MD_PAGES; ++p)
        if (p != 3 && p != MD_VP && p != MD_VPG) page(p, hdr);
#else
    build_main();
    for (int p : {0, 1, 2, 4}) page(p, hdr);
#endif
    char labels[MD_MAX_ITEMS][32];
    for (int off : {0, 8, 16})
    {
        g_md_xcount = off == 16 ? 4 : MD_MAX_ITEMS;
        for (int i = 0; i < g_md_xcount; ++i)
        {
            snprintf(labels[i], sizeof(labels[i]), "XML patch %d", off + i);
            g_md_xitems[i] = MD_IT[IT_MODE];
            g_md_xitems[i].label = i == g_md_xcount - 1 ? "More patches" : labels[i];
            g_md_xitems[i].help = g_help_max_s;
        }
        page(3, hdr);
    }
    vp_load(2, true);
    g_tvp.view = MD_VPV_HUB;
    md_vp_build(g_tvp, MD_VP);
    page(MD_VP, hdr);
    for (auto group : {"Camera & controls", "Characters", "Gore", "Picture", VP_BUILTIN_PRO
#if !G6_EXTRAS
                       , "New in this file (6)"
#endif
                      })
    {
        assert(vp_open(group));
        page(MD_VPG, hdr);
    }
#if G6_HX_FAST && G6_HX_DF
    for (int ups : {UPS_HELIXSR_FAST, UPS_HELIXSR_K_HYBRID})
    {
        md_state state = {};
        state.npresets = 1;
        state.preset_names[0] = "AUTO";
        state.preset_names[1] = "CUSTOM";
        state.hxk_hybrid = state.ls1_pack = true;
        state.v[IT_OUTPUT] = OUT_4K;
        state.v[IT_UPSCALER] = ups;
        state.v[IT_HX_DF] = 3;
        for (int finish : {4, 5}) // Bilinear and CR-SHARP
        {
            state.v[IT_HXE_FINISH] = state.v[IT_HXK_FINISH] = finish;
            md_build_pages(state);
            assert(md_row_of(4, ups == UPS_HELIXSR_FAST ? IT_HXE_FINISH : IT_HXK_FINISH) >= 0);
            assert((md_row_of(4, IT_HX_DF) >= 0) == (ups == UPS_HELIXSR_FAST));
            page(4, hdr, &state);
        }
    }
#endif
    md_stats_view s = {};
    s.rows = false, s.right = true;
    auto toast = [&](const char *a, const char *b) {
        s.note1 = a, s.note2 = b;
        compare(g_bpic, MS_W, MS_H, hdr, 0, [&](uint16_t *cv, int y, int h, bool) { md_render_stats(cv, s, y, h); });
    };
    for (auto &note : MD_CMP_NOTE) toast(note[0], note[1]);
    toast("FRAME GEN STARTING", "PLEASE WAIT");
    toast("APPLYING CHANGES", "A SHORT HITCH");
    toast("SWITCHING GENERATOR...", "PLEASE WAIT");
    toast("CHANGE NOT APPLIED", "RESTART THE GAME");
    toast("RESOLUTION APPLIED", "");
    toast("FRAME GEN ON", "120 FPS");
    toast("LSFG UNAVAILABLE", "CHECK PACK AND MEMORY");
    int banner = pic_claim(g_bpic);
    static uint32_t banner_color[MS_W * MS_H];
    static uint8_t banner_alpha[MS_W * MS_H];
    memcpy(banner_color, g_bpic.col[banner], sizeof(banner_color));
    memcpy(banner_alpha, g_bpic.alpha[banner], sizeof(banner_alpha));
    s = {};
    s.f4 = true, s.hdr = hdr, s.cpu_c = 95, s.gpu_c = 86, s.cpu_pct = 90, s.low_lock = true;
    s.frame_x100 = 12000, s.real_x100 = 4000, s.real_fps = 40, s.total_fps = 120, s.fg_on = true;
    compare(g_spic, MS_W, MS_H, hdr, 0, [&](uint16_t *cv, int y, int h, bool) { md_render_stats(cv, s, y, h); });
    for (int k : {1, 2})
    {
        s.bottom = k == 2;
        compare(g_spic, MB_W, MB_H, hdr, k, [&](uint16_t *cv, int, int, bool) { md_render_bar(cv, s); });
    }
    assert(g_bpic.front == banner);
    assert(!memcmp(banner_color, g_bpic.col[banner], sizeof(banner_color)));
    assert(!memcmp(banner_alpha, g_bpic.alpha[banner], sizeof(banner_alpha)));
    pic_release(g_bpic);
}

static void bench(bool hdr)
{
    build_main();
    md_view v = {};
    v.hdr = hdr;
    constexpr int runs = 40;
    double us[2] = {};
    for (int i = -4; i < runs; ++i)
        for (int j = 0; j < 2; ++j)
        {
            int b = j ^ (i & 1);
            v.sel = (i + 4) % g_md_rcount[0];
            clock_t start = clock();
            if (b)
            {
                md_snapshot snap;
                md_capture(snap, v);
                pic_draw(g_mpic, hdr, 0, MD_W, MD_H, [&](uint16_t *cv, int y) { md_render(cv, v, y, MENU_BAND, &snap); });
            }
            else
            {
                md_render(g_cv, v);
                int back = pic_back(g_mpic);
                md_convert(g_cv, g_mpic.col[back], g_mpic.alpha[back], hdr);
                pic_publish(g_mpic, back, hdr);
            }
            if (i >= 0) us[b] += (clock() - start) * 1e6 / CLOCKS_PER_SEC / runs;
        }
    printf("%s CPU us/frame (%d pairs): full %.1f banded %.1f\n", hdr ? "HDR" : "SDR", runs, us[0], us[1]);
}

int main(int argc, char **)
{
    md_init_tiling();
    allocation();
    if (argc > 1) { bench(false); bench(true); return 0; }
    memset(scratch, 0xa5, sizeof(scratch));
#if G6_EXTRAS
    test_widths();
#else
    build_main();
    for (int p : {0, 1, 2, 4}) {
        int n;
        const md_item *items = md_page_items(p, &n);
        for (int i = 0; i < n; ++i)
            if (items[i].help && *items[i].help) check_help(items[i].help, items[i].label);
    }
#endif
    char help[512];
    md_vp_help2(help, sizeof(help), "Not applied at this launch: no room beside frame generation's code", "Held");
    check_help(help, "VI-Patch code room");
    assert(g_help_max > 0 && g_help_max <= 848);
    suite(false);
    suite(true);
    assert(!g_fail);
    printf("Widest help rendered: %.1f px of 848\n", g_help_max);
    printf("PASS SDR+HDR: %d pictures, %d bands, %zu tiled color+alpha bytes, 0 differences, guards/publication/fallback OK\n",
           frames, bands, bytes);
}
