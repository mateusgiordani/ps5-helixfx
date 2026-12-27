#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static int hxk_f4_record_slot(/,/^}/p' ../helixsr_k_f4.inc > "$tmp/record.inc"
sed -n '/^static bool menu_k_sizes()/,/^}/p' ../../menu.inc > "$tmp/sizes.inc"
src=$tmp/src.inc
tr -d '\r' < ../helixsr_k_f4.inc > "$src"
sed -n '/^enum HxkHybridFinish/,/^static constexpr int HXK_SPATIAL/p' $src > "$tmp/enum.inc"
sed -n '/^enum HxkHybridFinish/,/^#define HXK_BYOF_FLAG/{ /HXK_BYOF_FLAG/!p; }' $src > "$tmp/pick.inc"
sed -n '/^    if (hxk_live.hybrid)$/,/^    }$/p' $src > "$tmp/sets.inc"
sed -n '/^static bool hxk_ls1_drop(/,/^}/p' $src > "$tmp/drop.inc"
sed -n '/^    if (k == HXK_PIPE_EASU && hxk_live.hybrid)/,/^        HxkStageMeta/{ /HxkStageMeta/!p; }' $src > "$tmp/stage.inc"
sed -n '/^        free(code);$/,/^        return ok;/{ /free(code)/!p; }' $src > "$tmp/again.inc"
grep -q 'hxk_spatial_compile' "$tmp/stage.inc" && grep -q 'hxk_live.linear' "$tmp/sets.inc"
grep -q 'hxk_ls1_compile' "$tmp/stage.inc" && grep -q -- '--g_f4.step' "$tmp/again.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -I"$tmp" -fsanitize=address,undefined \
    -fno-sanitize-recover=all hxk_easu_test.cpp -o "$tmp/test"
"$tmp/test"
