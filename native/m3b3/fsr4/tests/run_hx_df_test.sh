#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of the HX dark-spot fix (fsr4/hx_df.inc, hx_df.comp) under ASan + UBSan: the shader is compiled for Vulkan
# 1.1, optimised (-Os) and validated (spirv-val) both ways, and the real one goes into the test (hx_df_spv.h), which
# also reflects it. Real Model E packs as arguments: the descriptor pool fit and the colour redirect for each.
#   bash native/m3b3/fsr4/tests/run_hx_df_test.sh [model-e-*.hxbin ...]
# Needs glslangValidator / spirv-opt / spirv-val on PATH and the Vulkan headers (HX_VK_INCLUDE, default
# artifacts/PS5SX2/3rdparty/vulkan/include). Everything is built in a private temporary directory.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../../../.." && pwd)"
V="${HX_VK_INCLUDE:-$REPO/artifacts/PS5SX2/3rdparty/vulkan/include}"
[ -f "$V/vulkan/vulkan.h" ] || { echo "run_hx_df_test.sh: no Vulkan headers at $V (set HX_VK_INCLUDE)" >&2; exit 2; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
glslangValidator -V --target-env vulkan1.1 "$HERE/../hx_df.comp" -o "$T/hx_df.spv" >/dev/null
spirv-opt -Os "$T/hx_df.spv" -o "$T/hx_df.opt.spv"
spirv-val --target-env vulkan1.1 "$T/hx_df.spv"
spirv-val --target-env vulkan1.1 "$T/hx_df.opt.spv"
echo "hx_df.comp: glslang $(stat -c %s "$T/hx_df.spv") B, spirv-opt -Os $(stat -c %s "$T/hx_df.opt.spv") B, spirv-val (vulkan1.1) OK"
# the header the build embeds: setup.sh's own steps (glslang, -Os, the Wave32 generator tag, spirv-val), run from its text
python3 - "$HERE/../../setup.sh" "$T" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read().replace('\r\n', '\n')
m = re.search(r'    if \[ "\$G6_HX_DF" = 1 \]; then\n(      glslangValidator.*?)\n    fi\n', s, re.S)
assert m, 'setup.sh: the hx_df.comp step'
open(sys.argv[2] + '/spv.sh', 'w', newline='\n').write(m.group(1).replace('/tmp/', sys.argv[2] + '/') + '\n')
PY
M3="$HERE/../.." bash -e "$T/spv.sh" >/dev/null
# the shader as C++ (hx_df_glsl.h): its interface lines become globals, all else is its own text
sed -E -e 's/\r$//' -e '/^#(version|extension)/d' -e '/^layout\(local_size/d' \
    -e 's/^layout\(binding = 0, std140\) uniform Params/static struct Params/' \
    -e 's/^layout\([^)]*\) uniform (writeonly )?(texture2D|image2D)/static \2/' \
    -e 's/^void main\(\)/static void shader_main()/' "$HERE/../hx_df.comp" > "$T/hx_df_comp.inc"
cp "$HERE/hx_df_glsl.h" "$HERE/../hx_df.inc" "$T/"
# The canonical wave32 packs carry header flags 6 (as run_hx_bundle_test.sh with packs)
if (( $# )); then
    sed 's/h.flags != (HX_BUNDLE_FLAG_WAVE64 | HX_BUNDLE_FLAG_MVLO)/(& \&\& h.flags != 6u)/' "$HERE/../hx_bundle.h" > "$T/hx_bundle.h"
else
    cp "$HERE/../hx_bundle.h" "$T/hx_bundle.h"
fi
cp "$HERE/hx_df_test.cpp" "$T/test.cpp"
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror \
    -Wno-missing-field-initializers -fsingle-precision-constant -ffp-contract=off -I"$T" -I"$V" "$T/test.cpp" -o "$T/hx_df_test"
"$T/hx_df_test" "$@"
