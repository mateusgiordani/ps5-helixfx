# SPDX-License-Identifier: GPL-3.0-only
"""Validate private Model E packs (legacy, Wave32 default, and optional NT16) with C++ reader and spirv-val."""
import struct, subprocess, sys, tempfile
from hashlib import sha256
from pack_nt16 import NAME, BASE, NT, PROFILES, output_pipes, OP_IMAGE_WRITE, IMG_OP_NONTEMPORAL, SPV_VER_16
from pathlib import Path

here = Path(__file__).resolve().parent
a = here.parents[1] / 'artifacts'
packs = a / 'model-e-default'
legacy = sorted((a / 'byof-six').glob('model-e-[0-9]*.hxbin'))
if len(legacy) != 6:
    raise SystemExit('Expected six baseline packs')
new = [packs / p.name.replace('model-e-', 'model-e-w32-') for p in legacy]
nt_paths = set()
if '--nt16' in sys.argv:
    sys.argv.remove('--nt16')
    nt_dir = a / 'model-e-nt16'
    index = next(i for i, path in enumerate(new) if path.name == NAME)
    candidate_720 = nt_dir / NAME
    if sha256(new[index].read_bytes()).hexdigest() != BASE or sha256(candidate_720.read_bytes()).hexdigest() != NT:
        raise ValueError('NT16 control or variant differs from the measured 720-1440 profile')
    for i, base_path in enumerate(list(new)):
        cand = nt_dir / base_path.name
        if cand.is_file():
            new.append(cand)
            legacy.append(legacy[i])
            nt_paths.add(cand)


def check_nt_writes(words, expect_nt):
    ver = words[1]
    if expect_nt and ver != SPV_VER_16:
        raise ValueError(f'Expected SPIR-V 1.6 (0x10600) on NT16 output pipe, got {ver:#x}')
    i, writes, nt_writes = 5, 0, 0
    while i < len(words):
        length, op = divmod(words[i], 65536)
        if not length or i + length > len(words):
            raise ValueError('Malformed SPIR-V instruction')
        if op == OP_IMAGE_WRITE:
            writes += 1
            if length >= 5 and (words[i + 4] & IMG_OP_NONTEMPORAL):
                nt_writes += 1
        i += length
    if expect_nt:
        if writes != 16 or nt_writes != 16:
            raise ValueError(f'Expected 16/16 Nontemporal OpImageWrite, got {nt_writes}/{writes}')
    elif nt_writes != 0:
        raise ValueError(f'Unexpected Nontemporal OpImageWrite on non-output pipe: {nt_writes}')


with tempfile.TemporaryDirectory() as name:
    tmp = Path(name)
    exe = tmp / 'test'
    subprocess.run(['g++', '-std=c++17', '-I' + str(a / 'external-f8-heap'), str(here / 'wave_default_test.cpp'), '-o', exe],
                   check=True)
    subprocess.run([exe, *legacy, *new], check=True)
    count = 0
    for old, p in zip(legacy, new):
        b = p.read_bytes()
        orig = old.read_bytes()
        if b[16:40] != orig[16:40]:
            raise ValueError(f'{p} size or memory changed')
        nb, ni, nl, np, nd, ng, npl, blob = struct.unpack_from('<8I', b, 40)
        is_nt = p in nt_paths
        nt_outs = set(output_pipes(np)) if is_nt else set()
        for k in range(np):
            off, n = struct.unpack_from('<2I', b, 88 + 16 * (nb + ni) + 12 * nl + 16 * k)
            pos = len(b) - blob + off
            spv = b[pos:pos + n * 4]
            if is_nt:
                words = struct.unpack_from(f'<{n}I', spv, 0)
                check_nt_writes(words, k in nt_outs)
            subprocess.run([sys.argv[1] if len(sys.argv) > 1 else 'spirv-val', '--target-env', 'vulkan1.3', '-'],
                           input=spv, check=True)
            count += 1
    print(f'Validated SPIR-V modules: {count} (NT16 bundles: {len(nt_paths)}/{len(PROFILES)})')
