# SPDX-License-Identifier: GPL-3.0-only
"""Private HXPS5K01 BYOF pack from a local k_frame_prep recording."""
import argparse
from hashlib import sha256
from pathlib import Path
import re
import struct
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'helixsr'))
from k_nt_replay import SHAPES, variant
import ro_weights

AUX = ['expo_sum.spv', 'dump_reduce.spv', 'dump_expo.spv', 'dump_input.spv', 'dump_keep.spv']


def fnv(blob):
    h = 2166136261
    for b in blob:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def names(folder):
    net = re.findall(r'"(SPV_[A-Z0-9_]+\.spv)"', (folder/'ktable.h').read_text())
    if len(set(net)) != 28 or len(net) != 28:
        raise ValueError('Expected 28 network shaders')
    return AUX + net


# Pins mirror hxk_header_ok. KLY1 records the output only. Identify the
# input by the verified recording, never by a filename or scaling ratio.
PINS = {
    (1280, 720, 2560, 1440): (0x763cbbb2, 0xfcb5ecf4, 0xf1df3bde),
    (1920, 1080, 2560, 1440): (0x763cbbb2, 0x4f34b80b, 0x297a050f),
    (1280, 720, 3840, 2160): (0x16f65d72, 0x09d50d0d, 0x92050c73),
}


def build(folder, kernels, wave32, nt, validator, expected=None, ro=False):
    frames = (folder/'frames.bin').read_bytes()
    layout = frames[:2376]
    magic, w, h = struct.unpack_from('<4sII', layout)
    if magic != b'KLY1' or (w,h) not in ((2560,1440),(3840,2160)):
        raise ValueError('Unknown K profile')
    # Only first frame UBOs and parameter template, then 28x8 packed ranges.
    parts = [frames[5148:9916] + frames[2380:5068], (folder/'arena.bin').read_bytes()]
    signature = tuple(map(fnv, [layout] + parts))
    pair = next((key for key, value in PINS.items() if signature == value), None)
    if pair is None or pair[2:] != (w, h) or (expected and pair != expected):
        raise ValueError(f'{folder}: unverified or mismatched K trace, layout, template or tables')
    lw, lh = pair[:2]
    if ro:
        ro_weights.check_layout(layout, parts[0][4768:], parts[1])
    for i,name in enumerate(names(folder)):
        blob = ((folder if i < 5 else kernels)/name).read_bytes()
        if i == 32:
            shape = 'L4' if h == 2160 else 'L1080_1440' if lh == 1080 else 'L1440'
            if (name, sha256(blob).hexdigest()) != SHAPES[shape]:
                raise ValueError('K output shader does not match the recorded pair')
            blob = variant(blob, nt)
        if ro and i-5 in ro_weights.STAGES:
            blob = ro_weights.rewrite(blob, i-5)
        if wave32:
            blob = blob[:8] + struct.pack('<I',0x4832) + blob[12:]
        subprocess.run([validator,'--target-env','vulkan1.3','-'],input=blob,check=True)
        parts.append(blob)
    pos = 2836
    entries = bytearray()
    for blob in parts:
        entries.extend(struct.pack('<III',pos,len(blob),fnv(blob)))
        pos += len(blob)
    flags = 10 | int(wave32) | (4 if nt == 'all' else 0) | (ro_weights.FLAG if ro else 0)
    header = struct.pack('<8s7I',b'HXPS5K01',pos,flags,lw,lh,w,h,33) + entries + layout
    return header + struct.pack('<I',fnv(header)) + b''.join(parts)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('kernels',type=Path)
    p.add_argument('out',type=Path)
    p.add_argument('--wave32',action='store_true')
    p.add_argument('--nt',action='store_true')
    p.add_argument('--ro-weights',action='store_true',
                   help='Weight tables on read-only binding 14 (needs HelixFX 1.4.1 or newer)')
    p.add_argument('--validator',default='spirv-val')
    p.add_argument('--all', action='store_true',
                   help='Read frame-<lh>-<oh> directories under folder and write available pairs to out/')
    a = p.parse_args()
    if a.all:
        a.out.mkdir(parents=True, exist_ok=True)
        count = 0
        for ow, oh in ((2560, 1440), (3840, 2160)):
            for lw, lh in ((1280, 720), (1920, 1080), (2560, 1440)):
                folder = a.folder / f'frame-{lh}-{oh}'
                if not (folder / 'frames.bin').is_file():
                    print(f'{folder}: missing trace/layout')
                    continue
                data = build(folder, a.kernels, a.wave32, 'all' if a.nt else 'base',
                             a.validator, (lw, lh, ow, oh), a.ro_weights)
                prefix = 'model-k-w32' if a.wave32 else 'model-k'
                path = a.out / f'{prefix}-{lw}x{lh}-{ow}x{oh}.hxbin'
                if path.exists() and path.read_bytes() == data:
                    print(path, 'verified')
                else:
                    with path.open('xb') as f:
                        f.write(data)
                    print(path, len(data))
                count += 1
        if not count:
            p.error('No verified K traces found')
        sys.exit(0)
    data = build(a.folder,a.kernels,a.wave32,'all' if a.nt else 'base',a.validator,ro=a.ro_weights)
    with a.out.open('xb') as f:
        f.write(data)
    print(a.out,len(data))
