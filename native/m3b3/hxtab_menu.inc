// SPDX-License-Identifier: GPL-3.0-only
/* v1.5b, opt-in (/data/ps5-fg-native-tab): the module's half of the native Settings tab (menu.inc includes it after
 * menu_commit). The mailbox (hxtab_sync.h) <-> the menu's own values, through the menu's own rules: an edit from the
 * tab is the press it stands for (menu_commit), a row the menu greys or leaves out has no choices, and the worker
 * writes the switches as always. Without the switch nothing here runs. */
#include "hxtab_sync.h"

static hxs_mailbox g_hxs = HXS_INIT; /* .data: the loader finds it by its first 16 bytes */
static hxs_worker g_hxs_w;
static bool g_hxs_on = false; /* bring-up, once */

#if G6_FSR4_F4
/* the tab's choices as the menu's values, in hxtab_build.h's order; -1: not in this build */
#if defined(G6_HX_FAST) && G6_HX_FAST
#define HXN_UPS_FAST UPS_HELIXSR_FAST
#else
#define HXN_UPS_FAST -1
#endif
#if G6_HELIXSR_K_BYOF
#define HXN_UPS_K UPS_HELIXSR_K
#define HXN_UPS_KH UPS_HELIXSR_K_HYBRID
#else
#define HXN_UPS_K -1
#define HXN_UPS_KH -1
#endif
static const int8_t HXN_UPS[8] = {UPS_OFF, UPS_TAA, UPS_FSR4, UPS_FSR4FULL, UPS_HELIXSR, HXN_UPS_FAST, HXN_UPS_K, HXN_UPS_KH};
static const int8_t HXN_SAME[6] = {0, 1, 2, 3, 4, 5};
static const int8_t HXN_FIN_K[7] = {1, 6, 0, 2, 3, 4, 5}; /* the row: EASU, LANCZOS2-AR, CATMULL-ROM, JINC2-AR, BILINEAR, CR-SHARP, LS1 */
#if defined(G6_HX_FAST) && G6_HX_FAST
static const int8_t HXN_FIN_E[7] = {0, 1, 2, 3, 6, 4, 5}; /* CATMULL-ROM, LANCZOS2-AR, JINC2-AR, EASU, BILINEAR, CR-SHARP, LS1 */
#endif
static const int8_t HXN_GEN[5] = {GEN_MOTION, GEN_XRS, GEN_FSR3, GEN_LSFG, GEN_LSFG4};
static const int8_t HXN_TAA[2] = {1, 0}; /* SKIP, RUN: the row's 0 is RUN */
static_assert(MODE_40_120 == 0 && MODE_60_120 == 1 && MODE_30_60 == 2 && MODE_UNLOCKED == 3 && MODE_OFF == 4 &&
                  MODE_LOCK60_FG == 5 && OUT_1440 == 0 && OUT_4K == 1,
              "the tab's Mode and Output are the menu's");

struct hxn_row
{
    int id; /* -1: this build has no such row */
    const int8_t *table;
};
static const hxn_row HXN_ROW[HXS_ROWS] = {
    {IT_UPSCALER, HXN_UPS},
    {IT_RENDER, nullptr},
    {IT_OUTPUT, HXN_SAME},
#if G6_HELIXSR_K_BYOF
    {IT_HXK_FINISH, HXN_FIN_K},
#else
    {-1, HXN_FIN_K},
#endif
#if defined(G6_HX_FAST) && G6_HX_FAST
    {IT_HXE_FINISH, HXN_FIN_E},
#else
    {-1, HXN_SAME},
#endif
#if defined(G6_HX_DF) && G6_HX_DF
    {IT_HX_DF, HXN_SAME},
#else
    {-1, HXN_SAME},
#endif
    {IT_F4FG, nullptr},
    {IT_GEN, HXN_GEN},
    {IT_MODE, HXN_SAME},
    {IT_RCAS, HXN_SAME},
    {IT_COLOR, HXN_SAME},
    {IT_F4TAA, HXN_TAA},
    {IT_ULKEEP, HXN_SAME},
};

/* the row as the menu shows it now, or nullptr: not on a page, or greyed */
static const md_item *hxn_item(int id)
{
    static const int8_t pages[] = {0, 1, 2, 4};
    for (int p : pages)
    {
        int n = 0;
        const md_item *it = md_page_items(p, &n);
        for (int i = 0; i < n; i++)
            if (g_md_rowid[p][i] == id)
                return it[i].greyed || it[i].nvals < 2 ? nullptr : &it[i];
    }
    return nullptr;
}
/* menu_input's own conditions on a value */
static bool hxn_allowed(int id, int v)
{
    if (id == IT_UPSCALER)
    {
        if (g_ival[IT_UPSCALER] == UPS_PSSR)
            return false;
#if G6_HELIXSR_BYOF_ONLY
        if (v == UPS_FSR4 || v == UPS_FSR4FULL || (v == UPS_HELIXSR && !hx_byof_any_present()))
            return false;
#endif
#if G6_F4_EXTERNAL
        if ((v == UPS_FSR4 && !f4_ext_available(0)) || (v == UPS_FSR4FULL && !f4_ext_available(1)) ||
            (v == UPS_HELIXSR && !hx_byof_any_present()))
            return false;
#endif
#if defined(G6_HX_FAST) && G6_HX_FAST
        if (!menu_fast_allowed(v))
            return false;
#endif
#if G6_HELIXSR_K_BYOF
        if (!menu_k_allowed(v))
            return false;
#endif
    }
    if (id == IT_GEN)
    {
        if (md_is_motion_family(v))
            return g_ival[IT_MODE] == MODE_LOCK60_FG;
#if G6_HELIXSR_BYOF_ONLY
        return !md_is_lsfg(v);
#else
        return !md_is_lsfg(v) || (f4t_offered() && (v != GEN_LSFG4 || menu_lsfg4_available));
#endif
    }
    return true;
}
/* the size (MD_RENDER_VALS' index) a value of the Render row picks: menu_commit's */
static int hxn_render_size(int next)
{
#if G6_HELIXSR_K_BYOF
    if (menu_k_shown >= 0)
        return md_k_input(menu_k_shown, next);
#endif
    return g_render_top_shown + next < 3 ? g_render_top_shown + next : 2;
}
/* under the pad lock: what applies now, and what can be picked */
static void hxn_read(uint32_t *value, uint32_t *avail)
{
    for (int r = 0; r < HXS_ROWS; r++)
    {
        const hxn_row &w = HXN_ROW[r];
        value[r] = HXS_OTHER, avail[r] = 0;
        if (w.id < 0)
            continue;
        const md_item *it = hxn_item(w.id);
        if (r == HXS_RENDER)
        {
            value[r] = (uint32_t)g_render_size;
            for (int k = 0; it && g_render_top_shown >= 0 && k < it->nvals; k++)
                avail[r] |= 1u << hxn_render_size(k);
        }
        else if (r == HXS_FRAMEGEN) /* the layout (x2 / x3 / x4) stays the menu's */
            value[r] = g_ival[IT_F4FG] >= 1 ? 1u : 0u, avail[r] = it ? 3u : 0u;
        else
        {
            value[r] = hxs_to_native(w.table, HXS_COUNT[r], r == HXS_OUTPUT ? g_out_pick : g_ival[w.id]);
            for (uint32_t k = 0; it && k < HXS_COUNT[r]; k++)
                if (w.table[k] >= 0 && w.table[k] < it->nvals && hxn_allowed(w.id, w.table[k]))
                    avail[r] |= 1u << k;
        }
    }
}
/* under the pad lock: one changed row, as the press it stands for */
static void hxn_press(int r, uint32_t native, uint64_t now)
{
    const int id = HXN_ROW[r].id;
    if (id < 0)
        return;
    if (r == HXS_RENDER)
    {
        const md_item *it = hxn_item(id);
        for (int k = 0; it && g_render_top_shown >= 0 && k < it->nvals; k++)
            if (hxn_render_size(k) == (int)native)
            {
                menu_commit(id, k, now);
                return;
            }
        return;
    }
    if (r == HXS_FRAMEGEN)
    {
        if (!hxn_item(id)) return;
        const int cur = g_ival[IT_F4FG];
        if ((cur >= 1) == (native == 1u))
            return;
        if (cur >= 1)
            g_f4fg_last_on = cur;
        menu_commit(id, md_f4fg_press(cur, g_f4fg_last_on), now);
        return;
    }
    const int next = hxs_to_menu(HXN_ROW[r].table, HXS_COUNT[r], native);
    if (next < 0 || !hxn_item(id) || !hxn_allowed(id, next)) /* an earlier row of this request changed what applies */
        return;
    if (id == IT_GEN)
    {
        g_ival[IT_F4FG] = md_f4fg_for_gen(g_ival[IT_F4FG], next, g_f4fg_last_on);
        if (md_is_motion_family(next) && g_ival[IT_FGMULT] > 1)
            g_ival[IT_FGMULT] = 1;
    }
    menu_commit(id, next, now);
}
/* the worker, twice a second (menu_poll): a request goes in; once its switches are written, the answer */
static void hxn_poll(void)
{
    static hxs_request req;
    static bool waiting = false;
    static uint32_t want = 0;
    if (!__atomic_load_n(&g_hxs_on, __ATOMIC_ACQUIRE) || hxs_grant(&g_hxs) != HXS_G_READY)
        return;
    uint32_t value[HXS_ROWS], avail[HXS_ROWS];
    mpad_lock();
    const bool written = (int32_t)(__atomic_load_n(&g_menu_values_applied, __ATOMIC_ACQUIRE) - want) >= 0;
    hxn_read(value, avail);
    mpad_unlock();
    if (waiting && !written)
        return;
    if (waiting)
    {
        waiting = false;
        hxs_finish(&g_hxs, &g_hxs_w, &req, value, avail);
        flog("/data/ps5-framegen-logs/ps5-worker.txt", "native tab: request %u done (result %u, rows %#x)\n", req.id,
             __atomic_load_n(&g_hxs.status.result, __ATOMIC_ACQUIRE), req.rows);
    }
    else
        hxs_publish(&g_hxs, &g_hxs_w, value, avail);
    const uint64_t now = tsc();
    if (!hxs_collect(&g_hxs, &g_hxs_w, now, NS_TO_TSC(300000000ull), &req))
        return;
    /* the size and the output follow the upscaler, the generator follows the mode: the mode first, then in order */
    mpad_lock();
    if ((req.rows >> HXS_MODE) & 1u)
        hxn_press(HXS_MODE, req.value[HXS_MODE], now);
    for (int r = 0; r < HXS_ROWS; r++)
        if (((req.rows >> r) & 1u) && r != HXS_MODE)
            hxn_press(r, req.value[r], now);
    want = g_menu_values;
    mpad_unlock();
    waiting = true;
}
#else
static void hxn_poll(void) {}
#endif

/* bring-up: make the mailbox findable; wait (when a smaller overlay hangs on the answer) at most 2 s for the loader */
static bool hxn_open(bool wait)
{
    if (!__atomic_load_n(&g_hxs_on, __ATOMIC_ACQUIRE))
    {
        hxs_worker_init(&g_hxs_w);
        hxs_open(&g_hxs);
        __atomic_store_n(&g_hxs_on, true, __ATOMIC_RELEASE);
    }
    for (int i = 0; wait && i < 200 && hxs_grant(&g_hxs) == HXS_G_NONE; i++)
        usleep(10000);
    return hxs_grant(&g_hxs) == HXS_G_READY;
}
