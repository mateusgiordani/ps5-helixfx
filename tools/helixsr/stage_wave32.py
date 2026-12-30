# SPDX-License-Identifier: GPL-3.0-only
"""Apply only to the temporary build tree. Tag SPIR-V in the private pack."""
import os, sys, struct
from pathlib import Path
from pack_wave32 import replace
here=Path(__file__).resolve().parent
control=os.environ.get('HX_CONTROL64')=='1'
mark=0x4864 if control else 0x4832
def edit(p,*rules):
    s=p.read_text()
    for a,b in rules:
        if control:
            b=b.replace('0x4832u','0x4864u').replace('WAVE32 = 1u << 2','WAVE64 = 1u << 0').replace('WAVE32','WAVE64').replace('wave32','wave64').replace('W32','W64').replace('w32-','w64-')
        s=replace(s,a,b)
    p.write_text(s)

def tag(bundle,diagnostic=True):
    sys.path.insert(0,str(bundle.parent/'packer'))
    from pack_hxbin import fnv64,verify_bundle
    verify_bundle(bundle)
    raw=bytearray(bundle.read_bytes())
    nb,ni,nl,np,nd,ng,npl,blob=struct.unpack_from('<8I',raw,40)
    if diagnostic: assert np==16 and ng==53 and npl==3
    else: assert 0<np<=24 and 0<ng<=128 and npl==3
    parts=[]
    for k in range(np):
        off,n=struct.unpack_from('<2I',raw,88+16*(nb+ni)+12*nl+16*k)
        pos=len(raw)-blob+off
        assert raw[pos:pos+4]==b'\x03\x02#\x07' and n>=5 and pos+4*n<=len(raw)
        struct.pack_into('<I',raw,pos+8,mark)
        parts.append(raw[pos:pos+4*n])
    struct.pack_into('<Q',raw,72,fnv64(raw[88:]))
    bundle.write_bytes(raw)
    verify_bundle(bundle)
    if not diagnostic: return
    for k,spv in enumerate(parts):
        (bundle.parent/f'pipe{k:02}.spv').write_bytes(spv)

def stage(tree,src,out):
    m=tree/'native/m3b3/fsr4'
    edit(m/'hx_bundle.h',('HX_BUNDLE_FLAG_WAVE64 = 1u << 0','HX_BUNDLE_FLAG_WAVE32 = 1u << 2'),
         ('HX_BUNDLE_FLAG_WAVE64 |','HX_BUNDLE_FLAG_WAVE32 |'),
         ('expected wave64','expected wave32'),('model-e-%ux','model-e-w32-%ux'),
         ('if (h.reserved ||','if (h.lw!=1280 || h.lh!=720 || h.ow!=2560 || h.oh!=1440 || h.n_pipes!=16 || h.reserved ||'))
    edit(m/'helixsr_byof.inc',('w && w[0] == HX_SPV_MAGIC','w && p.spv_words >= 5 && w[2] == 0x4832u && w[0] == HX_SPV_MAGIC'),
         ('drop model-e-1920x1080','drop model-e-w32-1280x720'),
         ('int found = 0;',r'''F4L("HX W32 test: Model E 720p to 1440p, checking dispatch width\n");
    int found = 0;'''))
    p=m/'fsr4_f4.inc'
    anchor=next(l for l in p.read_text().splitlines() if 'to our fence, with our values' in l)
    edit(p,('#include "fsr4_f4_pm4.h"','#include "fsr4_f4_pm4.h"\n'+(here/'wave_guard.h').read_text()),
        (anchor,r'''#if G6_HELIXSR_BYOF
    if (f4_fam_e(V.family)) {
        static uint32_t noted = 0;
        if (ndisp <= 0 || !hx_w32_guard(body, n, (uint32_t)ndisp)) {
            if (!(noted & 8u)) F4L("HX W32 refused inline block build %u, expected %d direct wave32 dispatches\n", g_f4.build_id, ndisp);
            noted |= 8u;
            return false;
        }
        if (!(noted & (1u << s.hx_phase))) {
            F4L("HX W32 verified phase %u build %u: %d wave32 dispatches\n", (unsigned)s.hx_phase,g_f4.build_id,ndisp);
            noted |= 1u << s.hx_phase;
        }
    }
#endif
'''+anchor))
    if control:
        edit(p,('!(body[i+4] & 0x8000u)','(body[i+4] & 0x8000u)'))
    # vk_set_subgroup_size is a stub here. Override the three NIR fields only
    # for the diagnostic generator ID before the existing wave chooser runs.
    hook='      radv_shader_choose_subgroup_size(compiler_info, nir, &stage->key, vk_spirv_version(spirv, stage->spirv.size));'
    out.write_text(replace(src.read_text(),hook,'''      if (nir->info.stage == MESA_SHADER_COMPUTE && stage->spirv.size >= 20 &&
          ((const uint32_t *)spirv)[2] == 0x4832u) {
         nir->info.api_subgroup_size = 32;
         nir->info.min_subgroup_size = 32;
         nir->info.max_subgroup_size = 32;
      }
'''+hook))

    if control:
        edit(out,('== 0x4832u','== 0x4864u'), *[(f'nir->info.{x}_subgroup_size = 32;',f'nir->info.{x}_subgroup_size = 64;') for x in ('api','min','max')])

if __name__=='__main__':
    if sys.argv[1]=='tag':tag(Path(sys.argv[2]))
    elif sys.argv[1]=='stage':stage(*map(Path,sys.argv[2:]))
    else:raise ValueError(sys.argv[1])
