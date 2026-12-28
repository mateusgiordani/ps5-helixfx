#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
(
    cd "$here/../../../../tools/helixsr-byof"
    python3 -B -c 'import sys,test_pack_lsfg4 as t; sys.stdout.buffer.write(t.fixture())' > "$tmp/synthetic.pack"
)
sed -n '/^static bool f4_is_barrier(/,/^}/p' "$here/../fsr4_f4.inc" > "$tmp/barrier.inc"
sed -n '/^static uint32_t f4t_rec_end(/,/^}/p' "$here/../fsr4_f4t.inc" > "$tmp/export.inc"
inc=${VULKAN_INCLUDE:-${HX_PSBC:-$HOME/psbc}/t/third_party/Vulkan-Headers/include}
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers \
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
    -I"$inc" -I"$tmp" "$here/lsfg4_chain_test.cpp" -o "$tmp/test"
"$tmp/test" "$tmp/synthetic.pack" "$@"
