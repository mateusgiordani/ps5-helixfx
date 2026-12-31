// SPDX-License-Identifier: GPL-3.0-only
// HELIXSR E FAST (family 5, mode 6): Model E from the user's 1440p-output packs, unchanged, every block complete.
//   Output 4K:    the network writes a 2560x1440 image, hx_finish.inc takes it to 3840x2160.
//   Output 1440P: the same blocks as HELIXSR E, the network writes the game's output itself; no finish.
// Included by helixsr_byof.inc after hx_live. HELIXSR E (family 2) reads nothing of this file, K Hybrid's finish has its
// own switches (helixsr_k_f4.inc): a pick here changes neither.
#if G6_HX_FAST
#define HX_FAST_FLAG "/data/ps5-fg-upscaler-helixsr-fast"
/* the menu's "1440P to 4K" row, one switch at the most; none: Catmull-Rom, which also runs for a refused pick */
#define HX_FAST_LANCZOS_FLAG "/data/ps5-fg-hx-fast-finish-lanczos"
#define HX_FAST_BILINEAR_FLAG "/data/ps5-fg-hx-fast-finish-bilinear"
#define HX_FAST_SHARP_FLAG "/data/ps5-fg-hx-fast-finish-cr-sharp"
#define HX_FAST_JINC_FLAG "/data/ps5-fg-hx-fast-finish-jinc"
#define HX_FAST_EASU_FLAG "/data/ps5-fg-hx-fast-finish-easu"
#define HX_FAST_LS1_FLAG "/data/ps5-fg-hx-fast-ls1"

static int hx_fast_finish = HX_FIN_CATMULL_ROM; /* atomic: f4_poll writes it, the recorder reads it a block */
static int hx_fast_ls1, hx_fast_requested_ls1;  /* 0, else 1 + sharpness: applied, asked for */
static bool hx_fast_ls1_ready;                  /* the pack was good and its memory is part of the 4K rows' */

static int hx_fast_ls1_pick(void)
{
    return sw_on(HX_FAST_LS1_FLAG) && sw_on(HXK_LS1_PACK) ? hx_ls1_sharpness() : 0;
}
static int hx_fast_finish_pick(void)
{
    if (sw_on(HX_FAST_LS1_FLAG))
        return hx_fast_ls1_pick() ? HX_FIN_LS1 : HX_FIN_CATMULL_ROM;
    return sw_on(HX_FAST_BILINEAR_FLAG)  ? HX_FIN_BILINEAR
           : sw_on(HX_FAST_SHARP_FLAG)   ? HX_FIN_CR_SHARP
           : sw_on(HX_FAST_LANCZOS_FLAG) ? HX_FIN_LANCZOS2_AR
           : sw_on(HX_FAST_JINC_FLAG)    ? HX_FIN_JINC2_AR
           : sw_on(HX_FAST_EASU_FLAG)    ? HX_FIN_EASU
                                         : HX_FIN_CATMULL_ROM;
}
/* f4_defer, then f4_poll */
static void hx_fast_poll(void)
{
    hx_fast_requested_ls1 = hx_fast_ls1_pick();
    const int f = hx_fast_finish_pick();
    if (f == __atomic_load_n(&hx_fast_finish, __ATOMIC_ACQUIRE))
        return;
    __atomic_store_n(&hx_fast_finish, f, __ATOMIC_RELEASE);
    F4L("E FAST finish: %s picked\n", HX_FIN_NAMES[f]);
}
/* LS1 needs its memory in the chain's reservation: picking it, leaving it or another sharpness drains and rebuilds */
static bool hx_fast_changed(int mode)
{
    return mode == 6 && hx_fast_requested_ls1 != hx_fast_ls1;
}
/* for the menu: 0 no pack, 1 the pack is there, 2 and LS1 was picked and applied, but Catmull-Rom runs in its place */
static int hx_fast_ls1_menu(void)
{
    if (!sw_on(HXK_LS1_PACK))
        return 0;
    const int want = __atomic_load_n(&hx_fast_requested_ls1, __ATOMIC_ACQUIRE);
    return want && want == __atomic_load_n(&hx_fast_ls1, __ATOMIC_ACQUIRE) &&
           !__atomic_load_n(&hx_fast_ls1_ready, __ATOMIC_ACQUIRE) ? 2 : 1;
}
/* the 1440p-output packs there are: bit 0 720p, 1 1080p, 2 1440p input */
static unsigned hx_fast_input_mask(void)
{
    const unsigned m = __atomic_load_n(&hx_present_mask, __ATOMIC_ACQUIRE);
    unsigned r = 0;
    for (int i = 0; i < 3; i++)
        if (m & (1u << f4_e_pair(F4_FAST_AT + i)))
            r |= 1u << i;
    return r;
}
static const char *hx_fast_pairs_help(unsigned out_h)
{
    static const char *const text[2][8] = {
        {"E FAST needs a HELIXSR E pack for 1440P.", "E FAST 1440p input: 720p.", "E FAST 1440p input: 1080p.",
         "E FAST 1440p input: 720/1080p.", "E FAST 1440p input: 1440p.", "E FAST 1440p input: 720/1440p.",
         "E FAST 1440p input: 1080/1440p.", "E FAST 1440p input: 720/1080/1440p."},
        {"E FAST needs a HELIXSR E pack for 1440P.", "E FAST: 720p to 1440p, then 4K.", "E FAST: 1080p to 1440p, then 4K.",
         "E FAST: 720/1080p to 1440p, then 4K.", "E FAST: 1440p to 1440p, then 4K.",
         "E FAST: 720/1440p to 1440p, then 4K.", "E FAST: 1080/1440p to 1440p, then 4K.",
         "E FAST: 720/1080/1440p to 1440p, then 4K."}};
    return text[out_h == 2160u][hx_fast_input_mask()];
}

/* Back to Catmull-Rom, before the chain's first block. false: LS1 was not on */
static bool hx_fast_ls1_drop(const char *why)
{
    if (!hx_fast_ls1_ready)
        return false;
    hx_fast_ls1_ready = hx_live.fin.ls1 = false;
    for (int v = F4_FAST_AT + 3; v < F4_FAST_AT + HX_FAST_NVAR; ++v)
        if (f4_var_tab[v].scratch)
            f4_var_tab[v].scratch -= HXK_LS1_BYTES;
    F4L("E FAST finish: LS1 not used (%s) - Catmull-Rom\n", why);
    return true;
}
/* The six rows, from what hx_byof_probe found and the finish asked for */
static void hx_fast_rows(void)
{
    static const char *const names[HX_FAST_NVAR][2] = {
        {"HXF_1440p", "720p -> 1440p (E FAST)"},        {"HXF_1440q", "1080p -> 1440p (E FAST)"},
        {"HXF_1440aa", "1440p native AA (E FAST)"},     {"HXF_4k720", "720p -> 1440p -> 4K (E FAST)"},
        {"HXF_4k1080", "1080p -> 1440p -> 4K (E FAST)"}, {"HXF_4k1440", "1440p -> 1440p -> 4K (E FAST)"}};
    hx_fast_ls1 = hx_fast_requested_ls1;
    hx_fast_ls1_ready = false;
    if (hx_fast_ls1 && hx_fast_input_mask())
    {
        ls1::Pack pack;
        const char *const why = pack.verify(HXK_LS1_PACK);
        hx_fast_ls1_ready = !why;
        if (why)
            F4L("E FAST finish: LS1 asked, " HXK_LS1_PACK ": %s - Catmull-Rom\n", why);
        else
            F4L("E FAST finish: LS1 Performance, sharpness %d, +%.1f MiB VRAM\n", hx_fast_ls1 - 1,
                (double)HXK_LS1_BYTES / 1048576.0);
    }
    for (int i = 0; i < HX_FAST_NVAR; i++)
    {
        const HxByofPair &P = g_hx_pairs[f4_e_pair(F4_FAST_AT + i)];
        const bool four_k = i >= 3;
        f4_variant &V = f4_var_tab[F4_FAST_AT + i];
        V = {};
        V.name = names[i][0];
        V.what = names[i][1];
        V.family = 5;
        V.lw = P.lw, V.lh = P.lh;
        V.ow = four_k ? 3840u : P.ow, V.oh = four_k ? 2160u : P.oh;
        if (P.present)
        {
            V.scratch = P.vram_bytes;
#if G6_HX_STABILITY
            if (hx_filter_pair(P.lw, P.lh, P.ow, P.oh)) V.scratch += 8u << 20;
#endif
            if (four_k)
                V.scratch += HXK_MID_BYTES + (hx_fast_ls1_ready ? HXK_LS1_BYTES : 0u);
        }
        V.nk = (int)P.n_pipes + (four_k ? 1 : 0); /* the finish: one step that repeats */
    }
}
#endif
