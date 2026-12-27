#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d /tmp/hxlsfg.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/packs"
# Compile the original adopter verbatim without requiring Vulkan development headers.
cp "$here"/../../../third_party/lsfg-vk/lsfg_translate.{h,cpp} "$tmp/"
cat > "$tmp/lsfg_vk.h" <<'EOF'
#pragma once
#include <cstdint>
namespace lsfg { using u8 = uint8_t; using u32 = uint32_t; }
EOF
(
    cd "$here/../../../tools/helixsr-byof"
    python3 -B -c 'import sys, pathlib, test_pack_lsfg as t, test_pack_lsfg4 as v2; d=pathlib.Path(sys.argv[1]); t.fixtures(d); v2.fixtures(d.parent/"v2"); (d.parent/"source").write_bytes(t.spirv())' "$tmp/packs"
)
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all -fno-omit-frame-pointer -I"$tmp" "$tmp/lsfg_translate.cpp" "$here/lsfg_byof_test.cpp" -o "$tmp/test"
"$tmp/test" "$tmp/packs" "$@"
