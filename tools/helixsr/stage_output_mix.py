# SPDX-License-Identifier: GPL-3.0-only
"""Isolated Model E 720->1440 Wave32 output experiment. Host and console share sources."""
from pathlib import Path
import subprocess, sys
from wave_aco_trace import a, tmp, compile_one, once

# NIR source_blake3 of the marked SPIR-V as printed by _mesa_blake3_print.
guard = """
static bool hx_mix152(const nir_shader *s)
{
    static const uint32_t tag[8] = {
        0x88a750ab,0xce61c08c,0x1a9e9c55,0x023bfa66,
        0x2e0868f2,0xdd38619e,0x41f74282,0x139b3cc8
    };
    return s->info.stage == MESA_SHADER_COMPUTE &&
           s->info.api_subgroup_size == 32 &&
           !memcmp(s->info.source_blake3, tag, sizeof(tag));
}
"""
post = 'src/amd/vulkan/radv_postprocess_nir_standalone.c'
analysis = 'src/compiler/nir/nir_range_analysis.c'
anchor = '   NIR_PASS(_, stage->nir, nir_lower_memory_model);'
fp = once(Path(post).read_text(),'void\nradv_postprocess_nir(',guard+'\nvoid\nradv_postprocess_nir(')
fp = once(fp,anchor,anchor+"""
   if (hx_mix152(stage->nir)) {
      NIR_PASS(_, stage->nir, nir_opt_phi_precision);
      NIR_PASS(_, stage->nir, nir_opt_copy_prop);
      NIR_PASS(_, stage->nir, nir_opt_dce);
      NIR_PASS(_, stage->nir, nir_opt_cse);
   }""")
anchor = '      get_alu_num_lsb(state, q, result, src);'
lds = once(Path(analysis).read_text(),'static void\nprocess_num_lsb_query(',guard+'\nstatic void\nprocess_num_lsb_query(')
lds = once(lds,anchor,anchor+"""
   } else if (nir_def_instr_type(q.scalar.def) == nir_instr_type_phi) {
      nir_phi_instr *phi = nir_def_as_phi(q.scalar.def);
      nir_cf_node *node = &phi->instr.block->cf_node;
      nir_cf_node *prev = nir_cf_node_prev(node);
      if (!prev || prev->type != nir_cf_node_if || exec_list_length(&phi->srcs) != 2 ||
          !hx_mix152(nir_cf_node_get_function(node)->function->shader))
         return;
      if (!q.head.pushed_queries) {
         scalar_insert(state->range_ht, get_scalar_key(&q.head), 0);
         nir_foreach_phi_src(edge, phi)
            push_scalar_query(state, nir_get_scalar(edge->src.ssa, q.scalar.comp));
      } else if (q.head.pushed_queries == 2) {
         *result = MIN2(src[0],src[1]);
      }""")
sources = [(post,fp),(analysis,lds)]
if sys.argv[1:] == ['stage']:
    assert Path('/tmp/tree/native/m3b3').is_dir()
    for file,text in sources:
        (Path('/tmp')/Path(file).name).write_text(text)
elif sys.argv[1:2] == ['test'] and len(sys.argv) <= 3:
    profile = sys.argv[2] if len(sys.argv) == 3 else 'mix'
    sources, expected = {'mix': (sources, 'both'), 'fp16': (sources[:1], 'fp'),
                         'lds': (sources[1:], 'phi')}[profile]
    from wave_aco_trace import root
    out=a/f'{profile}-152-test'
    marker=a/'wave32-ps5/pipe14.spv'
    bundle=a/'model-e-default/model-e-w32-1280x720-2560x1440.hxbin'
    assert bundle.read_bytes().count(marker.read_bytes())==1
    subprocess.run(['gcc','-O2','-Iinclude','-Ilibpsbc','-I../Vulkan-Headers/include','-I../opengnm/include','-c',root/'tools/helixsr/k_psbc_probe.c','-o',tmp/'probe.o'],check=True)
    for file,text in sources:
        compile_one(file,Path(file).stem+'.o',text)
    files=sorted(marker.parent.glob('pipe??.spv'))
    assert len(files)==16
    for mode in ('control','mix'):
        dest=out/mode
        dest.mkdir(parents=True,exist_ok=True)
        objs=[tmp/(Path(f).stem+'.o') for f,_ in sources] if mode=='mix' else []
        subprocess.run(['g++',tmp/'probe.o',a/'k5f/gate/new.o',*objs,'libpsbc.pic.a','-o',tmp/'run','-ldl','-pthread'],check=True)
        r=subprocess.run([tmp/'run','-d',dest,*files],capture_output=True)
        (dest/'log').write_bytes(r.stdout+r.stderr)
        r.check_returncode()
    changed=[f.name for f in files if (out/'control'/(f.name+'.gfx')).read_bytes()!=(out/'mix'/(f.name+'.gfx')).read_bytes()]
    assert changed==[marker.name],changed
    for mode,base in [('control','ref'),('mix',expected)]:
        assert (out/mode/'pipe14.spv.gfx').read_bytes()==(a/'mix-trace'/base/'pipe14.spv.gfx').read_bytes()
    print(profile, 'Host matched both output binaries, other 15 unchanged')
else:
    raise SystemExit('use test or stage')
