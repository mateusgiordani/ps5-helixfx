# SPDX-License-Identifier: GPL-3.0-only
"""Two independent Model E variants, one loaded at a time. Temporary build tree only."""
from pathlib import Path
import sys
from stage_wave32 import stage,edit,here

def prepare(tree,src,driver):
    stage(tree,src,driver)
    m=tree/'native/m3b3/fsr4'
    edit(driver,('nir->info.max_subgroup_size = 32;\n      }\n      radv_shader_choose','''nir->info.max_subgroup_size = 32;
      } else if (nir->info.stage == MESA_SHADER_COMPUTE && stage->spirv.size >= 20 &&
                 ((const uint32_t *)spirv)[2] == 0x4864u) {
         nir->info.api_subgroup_size = 64;
         nir->info.min_subgroup_size = 64;
         nir->info.max_subgroup_size = 64;
      }
      radv_shader_choose'''))
    edit(m/'hx_bundle.h',('h.flags != (HX_BUNDLE_FLAG_WAVE32 | HX_BUNDLE_FLAG_MVLO)','(h.flags != 6u && h.flags != 3u)'),
         ('expected wave32','expected wave32 or wave64'))
    edit(m/'helixsr_byof.inc',
         ('{"HX_1440q", "1080p -> 1440p (BYOF)", 1920, 1080','{"HX_W64", "720p -> 1440p Wave64", 1280, 720'),
         ('{"HX_1440p", "720p -> 1440p (BYOF)"','{"HX_W32", "720p -> 1440p Wave32"'),
         ('HX W32 test','HX AB fullscreen test'),
         ('hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, P.lw, P.lh, P.ow, P.oh);','''if (i > 1) continue;
        snprintf(path,sizeof(path),"%s/model-e-w%u-1280x720-2560x1440.hxbin", HX_BYOF_DIR,i==0?64u:32u);'''),
         ('hx_bundle_check_header(hdr, &expected, err, sizeof(err)) &&','hdr.flags == (i==0?3u:6u) && hx_bundle_check_header(hdr, &expected, err, sizeof(err)) &&'),
         ('hx_bundle_path(path, sizeof(path), HX_BYOF_DIR, lw, lh, ow, oh);','''const bool w64 = g_f4.var == F4_FSR4_NVAR;
    snprintf(path,sizeof(path),"%s/model-e-w%u-1280x720-2560x1440.hxbin", HX_BYOF_DIR,w64?64u:32u);'''),
         ('if (!hx_bundle_check_header(hdr,','if (hdr.flags != (w64?3u:6u)) return refuse("wrong wave profile");\n    if (!hx_bundle_check_header(hdr,'),
         ('w[2] == 0x4832u','w[2] == (hx_live.view.hdr.flags == 3u ? 0x4864u : 0x4832u)'))
    guard=(here/'wave_guard.h').read_text()
    new=guard.replace('uint32_t expected)','uint32_t expected, bool w64)').replace('!(body[i+4] & 0x8000u)','(!!(body[i+4] & 0x8000u) == w64)')
    Path('/tmp/wave_guard.h').write_text(new)
    edit(m/'fsr4_f4.inc',(guard,new),
         ('static uint32_t noted = 0;','''static uint32_t noted = 0, last_build = ~0u;
        if (last_build != g_f4.build_id) { last_build=g_f4.build_id; noted=0; }
        const bool w64 = g_f4.var == F4_FSR4_NVAR;'''),
         ('ndisp <= 0 || !hx_w32_guard(body, n, (uint32_t)ndisp)','ndisp != (s.hx_phase==0?20:s.hx_phase==1?14:19) || !hx_w32_guard(body, n, (uint32_t)ndisp,w64)'),
         ('HX W32 refused','HX AB refused'),('direct wave32 dispatches','matching dispatches'),
         ('HX W32 verified phase %u build %u: %d wave32 dispatches','HX AB verified phase %u build %u: %d single-width dispatches'),
         ('static void f4_poll(void)\n{','''static int hx_ab_index = 1;
static void f4_poll(void)
{
    hx_ab_index = sw_on("/data/ps5-fg-hx-wave64") ? 0 : 1;'''),
         ('(flag ? f4_var_tab[v].family == mode - 1 : g_f4.var == v)','(flag ? (f4_var_tab[v].family == mode - 1 && (mode != 3 || v == F4_FSR4_NVAR + hx_ab_index)) : g_f4.var == v)'))
    menu=m.parent/'menu_draw.h'
    menu.write_text(menu.read_text().replace('#if G6_HX_STABILITY','#if 1 /* HX AB selector */'))
    edit(menu,('HelixSR stability", 3, {"OFF", "LIGHT", "STRONG"}','HelixSR wave", 2, {"WAVE32", "WAVE64"}'),
         (r'Filter grain at 720P to 1440P only.\nOFF keeps the original input.',r'Full screen 720P to 1440P. Switching reloads\nthe network and resets its history.'),
         ('f4rows[k] == IT_F4K_FG && s.v[IT_UPSCALER] == UPS_HELIXSR ? IT_HX_FILTER','f4rows[k] == IT_F4K_CMP && s.v[IT_UPSCALER] == UPS_HELIXSR ? IT_HX_FILTER'))
    edit(m.parent/'menu.inc',('#if G6_HX_STABILITY\n    g_ival[IT_HX_FILTER] = __atomic_load_n(&hx_filter_mode, __ATOMIC_ACQUIRE);\n#endif','    g_ival[IT_HX_FILTER] = flag_on("hx-wave64") ? 1 : 0;'),
         ('#if G6_HX_STABILITY\n        __atomic_store_n(&hx_filter_mode, g_ival[IT_HX_FILTER], __ATOMIC_RELEASE);\n#endif','        flag_set("hx-wave64", g_ival[IT_HX_FILTER] == 1);'))
    t=(here/'wave_guard_test.cpp').read_text().replace('i=2','i=3').replace('argc==3','argc==4').replace('i==1','i!=3').replace('word==0x4832','word==(i==2?0x4864:0x4832)').replace('0x8041u','i==2?0x41u:0x8041u').replace('plan.count));','plan.count,i==2));').replace('plan.count-1));','plan.count-1,i==2));').replace('Wave32 bundle','AB bundles')
    t=t.replace('assert(hx_w32_guard','assert(!hx_w32_guard(buf.data(),buf.size(),plan.count,i!=2));\n            assert(hx_w32_guard')
    Path('/tmp/wave_guard_test.cpp').write_text(t)
if __name__=='__main__':prepare(*map(Path,sys.argv[1:]))
