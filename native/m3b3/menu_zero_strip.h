// SPDX-License-Identifier: GPL-3.0-only
/* v1.5b, opt-in: how much memory the software overlay takes. Pure pieces for menu.inc, after menu_draw.h (host-tested
 * by tests/menu_zero_strip_test.cpp).
 *   BASE   the menu, the stats bar and the banner, as before (MENU_MEM_BYTES)
 *   STRIP  /data/ps5-fg-menu-strip: one 1024x64 line for the readings or a notice, in dense rows (1,179,712 bytes)
 *   ZERO   /data/ps5-fg-menu-zero: no overlay, 0 bytes
 * Without the software menu the settings are reachable only through the native tab: STRIP and ZERO need the loader's
 * READY (hxtab_sync.h). They also need the launch to give the overlay a block of its own: in a launch that may build
 * FSR3 or LSFG the overlay opens the shared 64 MiB block their images go into, so leaving it out saves nothing and
 * takes their room away. Anything else is BASE. */
#pragma once
enum mzs_mode
{
    MZS_BASE,
    MZS_STRIP,
    MZS_ZERO
};
static inline const char *mzs_name(int m) { return m == MZS_ZERO ? "ZERO" : m == MZS_STRIP ? "STRIP" : "BASE"; }

#define MZS_W 1024
#define MZS_H 64
#define MZS_X 1408 /* centred: (3840 - 1024) / 2 */
#define MZS_Y 24
#define MZS_CV_BYTES ((size_t)MZS_W * MZS_H * 8u)
#define MZS_COL_BYTES ((size_t)MZS_W * MZS_H * 4u)
#define MZS_ALPHA_BYTES ((size_t)MZS_W * MZS_H)
#define MZS_STRIP_BYTES (MZS_CV_BYTES + 2u * MZS_COL_BYTES + 2u * MZS_ALPHA_BYTES + 64u)
static_assert(MZS_STRIP_BYTES == 1179712u, "18 x 64 KiB and the alignment");
static_assert(MZS_X + MZS_W <= 3840 && MZS_Y + MZS_H <= 2160, "on the screen");

static inline size_t mzs_bytes(int mode, size_t base)
{
    return mode == MZS_ZERO ? 0u : mode == MZS_STRIP ? MZS_STRIP_BYTES : base;
}
/* wanted: is it worth waiting for the loader's answer at all */
static inline bool mzs_wanted(bool native_tab, bool zero, bool strip, bool own_block)
{
    return native_tab && own_block && (zero || strip);
}
static inline int mzs_pick(bool native_tab, bool zero, bool strip, bool own_block, bool ready)
{
    if (!ready || !mzs_wanted(native_tab, zero, strip, own_block))
        return MZS_BASE;
    return zero ? MZS_ZERO : MZS_STRIP;
}
/* the line: a notice while there is one (pink, its second part grey), or the readings that fit */
static void mzs_draw(uint16_t *cv, const md_stats_view &v)
{
    g_md_cw = MZS_W, g_md_ch = MZS_H, g_md_y0 = 0, g_md_y1 = MZS_H;
    memset(cv, 0, MZS_CV_BYTES);
    const md_rgb LABEL = {176, 182, 204}, VAL = {242, 244, 250}, NOTE = {255, 120, 230};
    const float y = 16.f, gap = 9.f, max_w = (float)MZS_W - 32.f;
    struct part
    {
        char s[40];
        md_rgb k;
        float before; /* the gap before it */
    } p[16];
    int n = 0;
    float w = 0.f;
    /* a group goes in whole or not at all */
    const auto group = [&](const part *g, int k) {
        float add = 0.f;
        for (int i = 0; i < k; i++)
            add += (n + i ? g[i].before : 0.f) + md_text_w(MF_STAT, g[i].s, 1.f);
        if (n + k > (int)(sizeof(p) / sizeof(p[0])) || w + add > max_w)
            return;
        for (int i = 0; i < k; i++)
            p[n++] = g[i];
        w += add;
    };
    const auto put = [](part &q, const char *s, md_rgb k, float before) {
        snprintf(q.s, sizeof(q.s), "%s", s);
        q.k = k, q.before = before;
    };
    part g[3];
    char s[32];
    if (v.note1 && v.note1[0])
    {
        put(g[0], v.note1, NOTE, 0.f);
        group(g, 1);
        if (v.note2 && v.note2[0])
            put(g[0], v.note2, LABEL, 3.f * gap), group(g, 1);
    }
    else if (v.rows)
    {
        const auto level = [&](int x, int warn, int hot) { return x < 0 ? LABEL : md_level_col(x, warn, hot); };
        md_num(s, sizeof(s), v.real_fps, ""), put(g[0], s, VAL, 3.f * gap), put(g[1], "REAL", LABEL, gap), group(g, 2);
        md_num(s, sizeof(s), v.total_fps, ""), put(g[0], s, VAL, 3.f * gap), put(g[1], "TOTAL", LABEL, gap), group(g, 2);
        put(g[0], "GPU", LABEL, 3.f * gap);
        md_num(s, sizeof(s), v.gpu_c, "°C"), put(g[1], s, level(v.gpu_c, 70, 85), gap);
        md_num(s, sizeof(s), v.gpu_mhz, " MHZ"), put(g[2], s, VAL, gap), group(g, 3);
        put(g[0], "CPU", LABEL, 3.f * gap);
        md_num(s, sizeof(s), v.cpu_c, "°C"), put(g[1], s, level(v.cpu_c, 70, 85), gap);
        md_num(s, sizeof(s), v.cpu_pct, "%"), put(g[2], s, VAL, gap), group(g, 3);
        put(g[0], "FAN", LABEL, 3.f * gap);
        md_num(s, sizeof(s), v.fan_pct, "%"), put(g[1], s, level(v.fan_pct, 70, 90), gap), group(g, 2);
    }
    float x = ((float)MZS_W - w) / 2.f;
    for (int i = 0; i < n; i++)
        x = md_stext(cv, x + (i ? p[i].before : 0.f), y, p[i].s, p[i].k);
}

/* the frame is in dst already (the plain copy): only the strip's covered texels are read from src and written again.
 * The same sums as md_blend_tile_sdr / _hdr */
static void mzs_blend(uint32_t *dst, const uint32_t *src, const uint32_t *col, const uint8_t *alpha, bool hdr)
{
    for (uint32_t y = 0; y < MZS_H; y++)
        for (uint32_t x = 0; x < MZS_W; x++)
        {
            const size_t k = (size_t)y * MZS_W + x;
            const uint32_t c = col[k], a = hdr ? alpha[k] : c >> 24;
            if (hdr ? !a : !c)
                continue;
            const uint32_t at = md_tile_index(MZS_X + x, MZS_Y + y, MD_BUF_TPR), d = src[at], ia = 256u - a - (a >> 7);
            const uint32_t bits = hdr ? 10u : 8u, top = (1u << bits) - 1u;
            uint32_t out = hdr ? d & 0xC0000000u : 0u;
            for (uint32_t sh = 0; sh < (hdr ? 30u : 32u); sh += bits)
            {
                const uint32_t v = ((((d >> sh) & top) * ia) >> 8) + ((c >> sh) & top);
                out |= (v < top ? v : top) << sh;
            }
            dst[at] = out;
        }
    _mm_sfence();
}
