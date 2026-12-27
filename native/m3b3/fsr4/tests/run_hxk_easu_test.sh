#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static int hxk_f4_record_slot(/,/^}/p' ../helixsr_k_f4.inc > "$tmp/record.inc"
sed -n '/^static bool menu_k_sizes()/,/^}/p' ../../menu.inc > "$tmp/sizes.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -I"$tmp" -fsanitize=address,undefined \
    -fno-sanitize-recover=all hxk_easu_test.cpp -o "$tmp/test"
"$tmp/test"
