# SPDX-License-Identifier: GPL-3.0-only
from pathlib import Path

if Path.cwd() != Path('/tmp/tree'):
    raise SystemExit('requires private build tree')
root = Path('native/m3b3')


def replace(name, anchor, value):
    path = root / name
    text = path.read_text()
    if text.count(anchor) != 1:
        raise ValueError((path, anchor))
    path.write_text(text.replace(anchor, value))


replace('hx_cost.inc', 'uint32_t ndisp, build;', 'uint32_t ndisp, build, simd;')
anchor = '#include "fsr4_f4_pm4.h"'
replace('fsr4/fsr4_f4.inc', anchor, anchor + '\n' + Path(__file__).with_name('wave_simd.h').read_text())
anchor = '        g_hxc_st.build = g_f4.build_id;'
replace('fsr4/fsr4_f4.inc', anchor, anchor + r"""
        g_hxc_st.simd = 0;
#if G6_HELIXSR_BYOF
        if (n != was && V.family == 2 && hx_wave32[g_f4.var-F4_FSR4_NVAR] &&
            V.lw == 1280 && V.lh == 720 && V.ow == 2560 && V.oh == 1440 &&
            (ndisp == 14 || ndisp == 19)) {
            const uint64_t sample = seq / HXC_EVERY;
            const bool enable = ((sample ^ (sample >> 2)) & 2u) != 0;
            if (hx_simd_trial(body, n, (uint32_t)ndisp, enable))
                g_hxc_st.simd = enable ? 2u : 1u;
            else {
                static bool warned = false;
                if (!warned) F4L("HX SIMD rejected packet layout, unchanged\n");
                warned = true;
            }
        }
#endif""")
anchor = '        if (sum+g.open+g.barriers+g.tail==g.total'
replace('hx_cost_log.inc', anchor,
        '        f4_cat(row,sizeof(row),&used," SIMD5=%u",g_hxc_st.simd);\n' + anchor)
