# SPDX-License-Identifier: GPL-3.0-only
"""Prefer the marked Wave32 package for each size. Retain unmarked legacy bundles."""
from pathlib import Path
import sys
from stage_wave32 import stage,edit

def prepare(tree,src,driver):
    stage(tree,src,driver)
    m=tree/'native/m3b3/fsr4'
    h=m/'hx_bundle.h'
    edit(h,('h.lw!=1280 || h.lh!=720 || h.ow!=2560 || h.oh!=1440 || h.n_pipes!=16 || ',''),
         ('h.flags != (HX_BUNDLE_FLAG_WAVE32 | HX_BUNDLE_FLAG_MVLO)','(h.flags != (HX_BUNDLE_FLAG_WAVE32 | HX_BUNDLE_FLAG_MVLO) && h.flags != 3u)'),
         ('expected wave32','expected wave32 or legacy wave64'))
    edit(m/'helixsr_byof.inc',
         ('static unsigned hx_present_mask = 0;', 'static unsigned hx_present_mask = 0;\nstatic bool hx_wave32[HX_BYOF_PAIRS];'),
         ('HX W32 test: Model E 720p to 1440p, checking dispatch width','HX Model E: prefer Wave32 per size, checking dispatch width'),
         ('const int fd = open(path, O_RDONLY);','''int fd = open(path, O_RDONLY);
        hx_wave32[i] = fd >= 0;
        if (fd < 0) {
            snprintf(path,sizeof(path),"%s/model-e-%ux%u-%ux%u.hxbin",HX_BYOF_DIR,P.lw,P.lh,P.ow,P.oh);
            fd = open(path,O_RDONLY);
        }'''),
         ('hx_bundle_check_header(hdr, &expected, err, sizeof(err)) &&','hdr.flags == (hx_wave32[i] ? 6u : 3u) && hx_bundle_check_header(hdr, &expected, err, sizeof(err)) &&'),
         ('hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, lw, lh, ow, oh);','''const bool use32=hx_wave32[f4_e_pair(g_f4.var)];
    if (use32) hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, lw, lh, ow, oh);
    else snprintf(path,sizeof(path),"%s/model-e-%ux%u-%ux%u.hxbin",HX_BYOF_DIR,lw,lh,ow,oh);'''),
         ('if (!hx_bundle_check_header(hdr,','if (hdr.flags != (use32 ? 6u : 3u)) return refuse("wave profile changed");\n    if (!hx_bundle_check_header(hdr,'),
         ('w[2] == 0x4832u','((w[2] == 0x4832u) == hx_wave32[f4_e_pair(g_f4.var)])'))
    edit(m/'fsr4_f4.inc',('if (f4_fam_e(V.family)) {\n        static uint32_t noted = 0;', '''#if G6_HELIXSR_K_BYOF
    if (f4_fam_k(V.family) && hxk_live.wave32) {
        static uint32_t k_noted = 0, k_last_build = ~0u;
        if (k_last_build != g_f4.build_id) { k_last_build = g_f4.build_id; k_noted = 0; }
        if (ndisp <= 0 || !hx_w32_guard(body, n, (uint32_t)ndisp)) {
            if (!(k_noted & 256u)) F4L("HXK W32 refused inline block build %u, expected %d direct wave32 dispatches\\n", g_f4.build_id, ndisp);
            k_noted |= 256u;
            return false;
        }
        const uint32_t bit = 1u << (s.hx_phase & 7u);
        if (!(k_noted & bit)) {
            F4L("HXK W32 verified phase %u build %u: %d wave32 dispatches\\n", (unsigned)s.hx_phase, g_f4.build_id, ndisp);
            k_noted |= bit;
        }
    }
#endif
    if (f4_fam_e(V.family) && hx_wave32[f4_e_pair(g_f4.var)]) {
        static uint32_t noted = 0, last_build = ~0u;
        if (last_build != g_f4.build_id) { last_build=g_f4.build_id; noted=0; }'''))

if __name__=='__main__':prepare(*map(Path,sys.argv[1:]))
