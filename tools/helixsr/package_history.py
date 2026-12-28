# SPDX-License-Identifier: GPL-3.0-only
"""Verify the local history/alpha build and export one self-contained test ELF."""
from hashlib import sha256
import json
from stage_ps5 import LOCAL, embedded_input


def package():
    capture = LOCAL / "model-e-1440-mvlo/gap/compact"
    native = LOCAL / "ps5-build/native"
    elf = (native / "one/ps5-fg-tester.elf").read_bytes()
    module = (native / "m3b3/vk.bin").read_bytes()
    data = (capture / "frame.bin").read_bytes()
    expected = (capture / "helixsr_f4_data.h").read_bytes() + "".join(embedded_input(data)).encode()
    if (native / "m3b3/fsr4/fsr4_f1_data.h").read_bytes() != expected:
        raise ValueError("staged sequence differs from the gap capture")
    if not elf.startswith(b"\x7fELF") or elf.count(module) != 1 or module.count(data) != 1:
        raise ValueError("missing or duplicate module or sequence")
    for marker in (b"History RGB Compact MVLO embedded sequence", b"History RGB frame",
                   b"RGB composition destination bytes", b"MVLO output", b"Vulkan allocations"):
        if marker not in module:
            raise ValueError(f"missing diagnostic {marker!r}")
    out = LOCAL / "ps5-mvlo-compact/helixsr-1440p-history-rgb.elf"
    out.parent.mkdir(exist_ok=True)
    out.write_bytes(elf)
    digest = sha256(elf).hexdigest()
    if sha256(out.read_bytes()).hexdigest() != digest:
        raise IOError("ELF readback mismatch")
    out.with_suffix(".sha256.json").write_text(json.dumps({out.name: digest}))
    print(out.name, len(elf), digest[:12])


if __name__ == "__main__":
    package()
