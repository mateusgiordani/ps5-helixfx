#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static void f4_base_unwind(/,/^}/p; /^static void f4_base_step(/,/^}/p' "$here/../fsr4_f4.inc" > "$tmp/base.inc"
inc=${VULKAN_INCLUDE:-${HX_PSBC:-$HOME/psbc}/t/third_party/Vulkan-Headers/include}
for only in 0 1; do
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Wno-missing-field-initializers -DG6_HELIXSR_BYOF_ONLY=$only \
        -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all -I"$tmp" -I"$inc" "$here/f4_base_test.cpp" -o "$tmp/test"
    "$tmp/test"
done
