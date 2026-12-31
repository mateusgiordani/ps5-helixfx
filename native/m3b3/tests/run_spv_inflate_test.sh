#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
glslangValidator -V --target-env vulkan1.1 -DFULL_FLOAT=1 --vn easu_raw fsr4/hxk_easu_4k.comp -o "$tmp/easu_raw.h"
# The generated finishes keep their own optimised words: compare with those, compiled again here
for n in lanczos2_ar catmull_rom jinc2_ar cr_sharp; do
    glslangValidator -V --target-env vulkan1.1 "fsr4/hxk_$n.comp" -o "$tmp/$n.spv"
    spirv-opt --target-env=vulkan1.1 -Os --strip-debug "$tmp/$n.spv" -o "$tmp/$n.spv"
    python3 -c 'import struct,sys; d=open(sys.argv[1],"rb").read(); print("static const uint32_t %s_raw[] = {%s};" % (sys.argv[2], ",".join(map(str, struct.unpack("<%dI" % (len(d)//4), d)))))' "$tmp/$n.spv" "$n"
done > "$tmp/spatial_raw.h.all"
grep '^static const' "$tmp/spatial_raw.h.all" > "$tmp/spatial_raw.h"
for pair in 'mvfg_spv_f4i fsr3_spv_f4s' 'mvfg_spv fsr3_spv'; do
    for name in $pair; do
        python3 pack_spv.py "$name.h" "$tmp/$name.packed.h"
    done
    read -r mv fs <<< "$pair"
    "${CXX:-g++}" -std=c++17 -O2 -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -I. -I"$tmp" \
        -DMV_HEADER="\"$mv.h\"" -DFS_HEADER="\"$fs.h\"" \
        -DMV_PACKED="\"$mv.packed.h\"" -DFS_PACKED="\"$fs.packed.h\"" \
        tests/spv_inflate_test.cpp -o "$tmp/test"
    "$tmp/test"
done
