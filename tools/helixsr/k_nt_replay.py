# SPDX-License-Identifier: GPL-3.0-only
"""Private BC250 K replay only. Never overwrite a source kernel or model."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

SHAPES = {
    'L1080_1440': ('SPV_OUT_LO_CONSTRELAX.spv','df43238e3de86345e9013efc888b62e87efb46817e636ca26197b19356f28ce9'),
    'L1440': ('SPV_OUT_SHAPE_22.spv','0de7ee30e947ccc15a3cd8bdbcd1c461b5170a7d23054e6cfccf66e9f81c5b4f'),
    'L4': ('SPV_OUT_SHAPE_38.spv','fbd3b1f35084a08aa0ba79a1c874dfc13a660de9af07c36c03f9208752fabf86'),
}


def variant(blob, profile):
    if hashlib.sha256(blob).hexdigest() not in [s[1] for s in SHAPES.values()]:
        raise ValueError('Unknown K output shader')
    if profile=='base':
        return blob
    bindings={'version':set(), 'all':{8,9,10,11},'eight':{8},'others':{9,10,11}}[profile]
    w=list(struct.unpack('<%dI'%(len(blob)//4),blob))
    w[1]=0x10600
    names,loads,stores={},{},[]
    i=5
    while i<len(w):
        n,op=divmod(w[i],65536)
        if op==71 and w[i+2]==33:
            names[w[i+1]]=w[i+3]
        if op==61:
            loads[w[i+2]]=w[i+3]
        if op==99:
            b=names[loads[w[i+1]]]
            stores.append(b)
            if n!=5 or w[i+4]&0x4000:
                raise ValueError('Unexpected image operands')
            if b in bindings:
                w[i+4]|=0x4000
        i+=n
    if stores!=[8,8,8,8,9,10,11]:
        raise ValueError(stores)
    return struct.pack('<%dI'%len(w),*w)


def reference(root, layout):
    # Only the original 4K recording stores its CRCs above the layout directory.
    folder = root if layout == 'L4' else root / layout
    return (folder / 'reference.txt').read_text().splitlines()


def run(root, layout, profile, count, wave, output):
    src=root/layout
    name,_=SHAPES[layout]
    ref=reference(root, layout)
    if not 0<count<=len(ref):
        raise ValueError(count)
    work=Path(tempfile.mkdtemp(prefix=layout+'-'+profile+'-',dir=output))
    for path in [src/'frames.bin',src/'arena.bin',*src.glob('*.spv')]:
        if path.name!=name:
            (work/path.name).symlink_to(path.resolve(strict=True))
    (work/name).write_bytes(variant((src/name).read_bytes(),profile))
    env={k:v for k,v in os.environ.items() if not k.startswith('K_')}
    env.update(K_RULES='1',K_DUMPED='riek')
    p=subprocess.run([src/'k_frame',str(count),str(wave)],env=env,cwd=work,
                     capture_output=True,text=True,timeout=180)
    (work/'frames.txt').write_text(p.stdout)
    (work/'times.txt').write_text(p.stderr)
    if p.returncode:
        raise RuntimeError(p.stderr[-500:])
    out=[' '.join(line.split()[:3]) for line in p.stdout.splitlines()]
    if out!=ref[:count]:
        raise ValueError(f'CRC mismatch or missing frame in {work}')
    timing,=re.findall(re.escape(name)+r' ([\d.]+)',p.stderr)
    total,=re.findall(r'GPU ms: median ([\d.]+)',p.stderr)
    print(layout,profile,count,wave,'output_mean_ms',timing,'frame_median_ms',total,'CRC_OK',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('frame',type=Path)
    parser.add_argument('output',type=Path)
    parser.add_argument('size',choices=SHAPES)
    parser.add_argument('profiles',nargs='+',choices=['base','all','version','eight','others'])
    parser.add_argument('--frames',type=int,default=480)
    parser.add_argument('--wave',type=int,choices=(32,64),default=32)
    args=parser.parse_args()
    for profile in args.profiles:
        run(args.frame.resolve(),args.size,profile,args.frames,args.wave,args.output.resolve())
