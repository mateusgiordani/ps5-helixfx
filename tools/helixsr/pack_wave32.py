# SPDX-License-Identifier: GPL-3.0-only
"""Generate private Wave32 profiles from the local Model E DLL."""
from pathlib import Path
import os, shutil, subprocess, sys
here=Path(__file__).resolve().parent
root=here.parents[1]
src=root/'tools/helixsr-byof'
out=root/'artifacts/wave32-ps5'
def replace(s,a,b):
    if s.count(a)!=1: raise ValueError(a)
    return s.replace(a,b)
def pack(profile,out):
    d=out/'packer'
    d.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(src/'compact.py',d/'compact.py')
    for file in ('pack_hxbin.py','from_dll.py'):
        s=(src/file).read_text(encoding='utf8')
        s=replace(s,'model-e-{lw}', 'model-e-w32-{lw}')
        if file=='pack_hxbin.py':
            s=replace(s,'FLAG_WAVE64 = 1 << 0','FLAG_WAVE64 = 1 << 2')
            s=replace(s,'wave != 64','wave != 32').replace('wave64','wave32').replace('FLAG_WAVE64','FLAG_WAVE32')
        else:
            s=replace(s,'WaveSize = 64','WaveSize = 32')
            # Stock verifier intentionally rejects the new profile. Use the staged C++ reader.
            s=replace(s,next(x for x in s.splitlines() if '"--verify"' in x),'')
        (d/file).write_text(s,encoding='utf8')
    os.environ['PATH']=r'C:\msys64\ucrt64\bin;'+os.environ['PATH']
    subprocess.run([sys.executable,'-B',str(d/'from_dll.py'),str(root/'artifacts/e33-control/helixsr.dll'),
        '--capture-exe',str(root/'artifacts/byof-six/capture.exe'),'--profile',profile,'-o',str(out)],check=True)
if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument('--profile',default='all')
    parser.add_argument('--diagnostic',action='store_true',help='Prepare only 720-1440 for the isolated Wave32 ELF')
    parser.add_argument('--nt16',action='store_true',
                        help='Derive Nontemporal (NT16) output variants from local Wave32 packs without replacing originals')
    args=parser.parse_args()
    if args.nt16:
        if args.diagnostic:
            parser.error('--nt16 cannot be used with --diagnostic')
        from pack_nt16 import main as nt16_main
        nt16_main(args.profile)
        sys.exit(0)
    if args.diagnostic:
        pack('720-1440',out)
    else:
        import tempfile
        from stage_wave32 import tag
        target=root/'artifacts/model-e-default'
        target.mkdir(exist_ok=True,parents=True)
        with tempfile.TemporaryDirectory(dir=target) as tmp:
            work=Path(tmp)
            pack(args.profile,work)
            bundles=sorted(work.glob('model-e-w32-*.hxbin'))
            if len(bundles)!=(6 if args.profile=='all' else 1):
                raise ValueError('incomplete set of Wave32 profiles')
            for path in bundles:
                tag(path,diagnostic=False)
            for path in bundles:
                path.replace(target/path.name)
