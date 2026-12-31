# SPDX-License-Identifier: GPL-3.0-only
"""Compress a selected gen_*_spv_h.sh header at staging time, preserving its ABI macros."""
import re
import struct
import sys
import zlib
from pathlib import Path


def pack(source):
    arrays = list(re.finditer(r"static const uint32_t (g_(mvfg|fsr3|hxk_easu|hxk_ls1|hxk_spatial|prism5_fsr31)_spv)(\d+)\[\] = \{([^}]+)\};", source))
    base = arrays[0][1]
    words = re.search(rf"static const uint32_t {base}_words\[(\d+)\] = \{{([^}}]+)\}};", source)
    sizes = list(map(int, words[2].split(",")))
    if len(arrays) != len(sizes) or len(sizes) != int(words[1]):
        raise ValueError("inconsistent pass count")
    lines = [source[:arrays[0].start()], '#include "spv_inflate.h"',
             f'#define {arrays[0][2].upper()}_SPV_PACKED 1', words[0]]
    entries = []
    for i, match in enumerate(arrays):
        if match[1] != base or int(match[3]) != i or not 5 <= sizes[i] <= 131072:
            raise ValueError(f"invalid pass {i}")
        values = [int(v, 16) for v in match[4].rstrip().rstrip(",").split(",")]
        raw = struct.pack(f"<{sizes[i]}I", *values)
        if values[0] != 0x07230203:
            raise ValueError("bad SPIR-V magic")
        encoder = zlib.compressobj(9, wbits=-15)
        data = encoder.compress(raw) + encoder.flush()
        name = f"{base}_deflate{i}"
        lines.append(f"static const uint8_t {name}[] = {{")
        for j in range(0, len(data), 24):
            lines.append("  " + ",".join(map(str, data[j:j+24])) + ",")
        lines.append("};")
        entries.append(f"    {{{name}, sizeof({name}), {zlib.crc32(raw)}u}},")
    lines.extend([f"static const spv_blob {base}_packed[] = {{", *entries, "};", ""])
    return "\n".join(lines)


if __name__ == "__main__":
    Path(sys.argv[2]).write_text(pack(Path(sys.argv[1]).read_text()))
