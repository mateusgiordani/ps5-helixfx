# SPDX-License-Identifier: GPL-3.0-only
"""Private HXPS5K01 BYOF pack from a local k_frame_prep recording."""
import argparse
import ctypes
import errno
import os
import tempfile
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


CAP = 32 << 20
PART_CAP = 4 << 20
OUTPUT = {
    720: (0x6b374172, 0xaf4051b6, 0xdd95a063, 0x38f07957),
    1080: (0x18dec413, 0x6181f157, 0x757164e6, 0x145b73aa),
}


def check_size(size, pos=2836):
    if not 20 <= size <= PART_CAP or size % 4 or pos + size > CAP:
        raise ValueError("invalid K part size or bundle exceeds 32 MiB")


def part(path):
    check_size(path.stat().st_size)
    with path.open("rb") as src:
        data = src.read(PART_CAP + 1)
    check_size(len(data))
    return data


def build(folder, kernels, wave32, nt, validator, expected=None, ro=False):
    with (folder/'frames.bin').open('rb') as src:
        frames = src.read(9916)
    layout = frames[:2376]
    magic, w, h = struct.unpack_from('<4sII', layout)
    if magic != b'KLY1' or (w,h) not in ((2560,1440),(3840,2160)):
        raise ValueError('Unknown K profile')
    # Only first frame UBOs and parameter template, then 28x8 packed ranges.
    parts = [frames[5148:9916] + frames[2380:5068], part(folder/'arena.bin')]
    if list(map(len, parts)) != [7456, 3619700]:
        raise ValueError(f"{folder}: unexpected template or table size")
    signature = tuple(map(fnv, [layout] + parts))
    pair = next((key for key, value in PINS.items() if signature == value), None)
    if pair is None or pair[2:] != (w, h) or (expected and pair != expected):
        raise ValueError(f'{folder}: unverified or mismatched K trace, layout, template or tables')
    lw, lh = pair[:2]
    if ro:
        ro_weights.check_layout(layout, parts[0][4768:], parts[1])
    for i,name in enumerate(names(folder)):
        blob = part((folder if i < 5 else kernels)/name)
        if i == 32:
            shape = 'L4' if h == 2160 else 'L1080_1440' if lh == 1080 else 'L1440'
            if (name, sha256(blob).hexdigest()) != SHAPES[shape]:
                raise ValueError('K output shader does not match the recorded pair')
            blob = variant(blob, nt)
        if ro and i-5 in ro_weights.STAGES:
            blob = ro_weights.rewrite(blob, i-5)
        if wave32:
            blob = blob[:8] + struct.pack('<I',0x4832) + blob[12:]
        check_size(len(blob), 2836 + sum(map(len, parts)))
        if i == 32 and h == 1440 and fnv(blob) != OUTPUT[lh][int(wave32) + 2 * int(nt == 'all')]:
            raise ValueError("transformed K output shader hash mismatch")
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


def rename_exclusive(staged, path):
    if not sys.platform.startswith("linux"):
        return False
    rename = getattr(ctypes.CDLL(None, use_errno=True), "renameat2", None)
    if rename is None:
        return False
    if rename(-100, os.fsencode(staged), -100, os.fsencode(path), 1) == 0:
        return True
    code = ctypes.get_errno()
    if code in (errno.ENOSYS, errno.EOPNOTSUPP, errno.EINVAL, errno.EPERM):
        return False
    raise OSError(code, os.strerror(code), path)


def publish(path, data):
    """Verify a sibling file, then publish with the original exclusive-create policy."""
    if len(data) > CAP:
        raise ValueError("K bundle exceeds 32 MiB")
    tmp = tempfile.NamedTemporaryFile(dir=path.parent, prefix=path.name + '.', delete=False)
    staged = Path(tmp.name)
    try:
        with tmp as out:
            if out.write(data) != len(data):
                raise OSError('short K bundle write')
            out.flush()
            os.fsync(out.fileno())
        if staged.read_bytes() != data:
            raise OSError('K bundle verification failed')
        if os.name == 'nt':
            staged.rename(path)  # Windows refuses an existing destination
        elif not rename_exclusive(staged, path):
            try:
                os.link(staged, path)  # POSIX rename would overwrite a concurrent winner
            except FileExistsError:
                raise
            except OSError:
                # Filesystems without hard links (exFAT/FAT/SMB): exclusive create + verify.
                fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600)
                try:
                    with os.fdopen(fd, 'wb') as out:
                        if out.write(data) != len(data):
                            raise OSError('short K bundle write')
                        out.flush()
                        os.fsync(out.fileno())
                    if path.read_bytes() != data:
                        raise OSError('K bundle verification failed')
                except BaseException:
                    path.unlink(missing_ok=True)
                    raise
    finally:
        staged.unlink(missing_ok=True)


def batch(a):
    a.out.mkdir(parents=True, exist_ok=True)
    supported = {f'frame-{pair[1]}-{pair[3]}': pair for pair in PINS}
    for folder in sorted(a.folder.glob('frame-*')):
        if folder.is_dir() and folder.name not in supported:
            print(f'{folder}: unsupported pair, skipped')
    count = 0
    for name, pair in supported.items():
        lw, lh, ow, oh = pair
        folder = a.folder / name
        if not (folder / 'frames.bin').is_file():
            print(f'{folder}: missing trace/layout')
            continue
        data = build(folder, a.kernels, a.wave32, 'all' if a.nt else 'base',
                     a.validator, pair, a.ro_weights)
        prefix = 'model-k-w32' if a.wave32 else 'model-k'
        path = a.out / f'{prefix}-{lw}x{lh}-{ow}x{oh}.hxbin'
        if path.exists() and path.read_bytes() == data:
            print(path, 'verified')
        else:
            publish(path, data)
            print(path, len(data))
        count += 1
    return count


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
    try:
        if a.all:
            if not batch(a):
                p.error('No verified K traces found')
            sys.exit(0)
        data = build(a.folder,a.kernels,a.wave32,'all' if a.nt else 'base',a.validator,ro=a.ro_weights)
        publish(a.out, data)
        print(a.out,len(data))
    except (OSError, ValueError, struct.error, subprocess.CalledProcessError, IndexError, KeyError) as exc:
        p.error(f"{a.folder}: {exc}")
