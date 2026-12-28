#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Verify the local module, frame and host result before staging a hardware test."""
from hashlib import sha256
import json
import shutil
import argparse

from compile_frame import BASE, compile_frame
from compare_output import compare


def package(sequence=False, profile=False, timers=False, bench=False, batch_ab=False, fence_ab=False):
    if fence_ab and batch_ab:
        raise ValueError("select one comparison")
    bench = bench or batch_ab or fence_ab
    timers = timers or bench
    profile = profile or timers
    sequence = sequence or profile
    source = BASE / "sequence" if sequence else BASE
    frame = "helixsr-sequence.bin" if sequence else "helixsr-frame.bin"
    result = "helixsr-sequence.rgba16" if sequence else "helixsr-result.rgba16"
    if profile:
        result = "helixsr-profile.rgba16"
    native = BASE / "ps5-build/native"
    module = (native / "m3b3/vk.bin").read_bytes()
    elf = (native / "one/ps5-fg-tester.elf").read_bytes()
    if elf[:6] != b"\x7fELF\x02\x01" or elf.count(module) != 1:
        raise ValueError("ELF must contain the exact staged module")
    markers = [("/data/"+frame).encode(), ("/data/"+result).encode()]
    if timers:
        if any(path in module for path in markers) or b"Submitting pass" in module:
            raise ValueError("unexpected file-based replay")
        markers = [b"GPU frame %u total", b"PS5 baseline frame", b"Embedded sequence"]
    for marker in (b"Model E off-screen test", *markers, b"submit and wait" if profile else b"Submitting pass",
                   b"Frame checksum mismatch"):
        if marker not in module:
            raise ValueError("wrong module")
    compile_frame(source)
    staged = native / "m3b3/fsr4/fsr4_f1_data.h"
    expected = (source / "helixsr_f4_data.h").read_bytes()
    if timers:
        from stage_ps5 import embedded_header
        expected += "".join(embedded_header(source)).encode("ascii")
        if module.count((source / "frame.bin").read_bytes()) != 1:
            raise ValueError("embedded sequence mismatch")
    if expected != staged.read_bytes():
        raise ValueError("frame mismatch, restage and rebuild")
    ref = (source / "reference.rgba16").read_bytes()
    replay = (source / "replay.rgba16").read_bytes()
    if ref != replay or not compare(ref, replay, 0):
        raise ValueError("host replay differs from the local reference")
    if sequence:
        control = (BASE / "reset/reference.rgba16").read_bytes()
        size = 384*216*8
        if len(ref) != 5*size or len(control) != len(ref):
            raise ValueError("expected five small frames")
        matches = [ref[i:i+size] == control[i:i+size] for i in range(0, len(ref), size)]
        if matches != [True, False, False, False, True] or ref[:size] != ref[-size:]:
            raise ValueError("history/reset control mismatch")
    if timers:
        if (b"Benchmark round" in module) != bench:
            raise ValueError("wrong benchmark mode")
        if bench and b"queue split: submit" not in module:
            raise ValueError("missing queue instrumentation")
        if (b"Queue frame %u calls" in module) != batch_ab:
            raise ValueError("wrong batch comparison mode")
        if (b"Compute sync %s" in module) != fence_ab:
            raise ValueError("wrong synchronization comparison mode")
        mode = "fence-ab" if fence_ab else "batch-ab" if batch_ab else "split" if bench else "timers"
        folder = BASE / ("ps5-" + mode)
        folder.mkdir(exist_ok=True)
        name = f"helixsr-{mode}.elf"
        (folder / name).write_bytes(elf)
        (folder / "sha256.json").write_text(json.dumps({name: sha256(elf).hexdigest()}, indent=2))
        print(f"Verified embedded test under artifacts/{folder.name}")
        return
    folder = BASE / ("ps5-sequence" if sequence else "ps5-test")
    if profile:
        if b"/data/helixsr-state.bin" not in module or b"Submitting pass" in module:
            raise ValueError("wrong profiling mode")
        if (source / "frame.bin").read_bytes() != (folder / frame).read_bytes():
            raise ValueError("profile input differs from previous sequence")
        folder = BASE / "ps5-profile"
    folder.mkdir(exist_ok=True)
    name = "helixsr-sequence.elf" if sequence else "helixsr-test.elf"
    if profile:
        name = "helixsr-profile.elf"
    (folder / name).write_bytes(elf)
    shutil.copyfile(source / "frame.bin", folder / frame)
    shutil.copyfile(source / "reference.rgba16", folder / "reference.rgba16")
    files = [name, frame, "reference.rgba16"]
    if sequence:
        shutil.copyfile(source / "bc.rgba16", folder / "bc.rgba16")
        files.append("bc.rgba16")
    if profile:
        for f in ("state.bin", "bc-state.bin"):
            if (source / f).stat().st_size != 5*(8+384*216*20):
                raise ValueError("wrong state file size")
            shutil.copyfile(source / f, folder / f)
            files.append(f)
    checks = {f: sha256((folder / f).read_bytes()).hexdigest() for f in files}
    (folder / "sha256.json").write_text(json.dumps(checks, indent=2), encoding="ascii")
    print(f"Verified local bundle under artifacts/{folder.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sequence", action="store_true")
    parser.add_argument("--profile", action="store_true")
    parser.add_argument("--fence-ab", action="store_true")
    parser.add_argument("--batch-ab", action="store_true")
    parser.add_argument("--bench", action="store_true")
    parser.add_argument("--timers", action="store_true")
    package(**vars(parser.parse_args()))
