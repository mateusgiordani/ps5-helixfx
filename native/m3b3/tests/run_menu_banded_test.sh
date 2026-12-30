#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
B=$(mktemp -d)
trap 'rm -rf "$B"' EXIT
# Exercise the actual carve, allocation and publication paths with host allocator stubs.
sed -n '/^struct menu_pic$/,/^static bool menu_alloc(void)$/p; /^static bool menu_alloc(void)$/,/^}/ { /^static bool menu_alloc(void)$/!p; }' ../menu.inc > "$B/picture.inc"
flags=(-std=c++20 -mavx2 -DG6_FSR4_F4=1 -DG6_FSR4_LSFG=1 -DG6_HELIXSR_BYOF=1 -DG6_HELIXSR_K_BYOF=1 -I"$B")
"${CXX:-c++}" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all menu_banded_test.cpp -o "$B/check"
"$B/check"
"${CXX:-c++}" "${flags[@]}" -O3 menu_banded_test.cpp -o "$B/time"
"$B/time" --bench
