#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static int hxk_f4_record_slot(/,/^}/p' ../helixsr_k_f4.inc > "$tmp/record.inc"
sed -n '/^static inline int md_k_input(/,/^}/p' ../../menu_draw.h > "$tmp/sizes.inc"
# Exercise live menu read, selection, refresh and write, including restart defaults.
tr -d '\r' < ../../menu.inc > "$tmp/menu.inc"
{
    sed -n '/^static int menu_render_launch_top(void)$/,/^}/p' "$tmp/menu.inc"
    sed -n '/^static int menu_k_shown/,/^}/p; /^static int menu_k_inputs()/,/^}/p; /^static bool menu_k_allowed(/,/^}/p; /^static bool menu_k_sizes()/,/^}/p; /^static void menu_render_write(/,/^}/p' "$tmp/menu.inc"
    echo 'static void read_picks() {'
    sed -n '/g_ival\[IT_UPSCALER\] = flag_on("upscaler-taa")/p; /if .*flag_on("upscaler-helixsr-k/,+1p; /g_out_pick = flag_on("output-4k")/p; /g_render_size = flag_on("render-720")/p' "$tmp/menu.inc"
    echo '}'
    echo 'static void write_picks() {'
    sed -n '/flag_set("upscaler-taa"/p; /flag_set("upscaler-helixsr-k/p' "$tmp/menu.inc"
    echo 'menu_render_write(g_render_size, g_out_pick, menu_k_shown >= 0, menu_out_live()); }'
    # Reset the once-only guard for each simulated process.
    tr -d '\r' < ../../upscale_live.inc | sed -n '/^#define UL_FLAG_/p; /^static void ul_start_native(void)$/,/^}/{s/static int done/int done/;p;}'
} >> "$tmp/sizes.inc"
src=$tmp/src.inc
tr -d '\r' < ../helixsr_k_f4.inc > "$src"
sed -n '/^enum HxkHybridFinish/,/^static constexpr int HXK_SPATIAL/p' $src > "$tmp/enum.inc"
sed -n '/^enum HxkHybridFinish/,/^#define HXK_BYOF_FLAG/{ /HXK_BYOF_FLAG/!p; }' $src > "$tmp/pick.inc"
sed -n '/^    if (hxk_live.hybrid)$/,/^    }$/p' $src > "$tmp/sets.inc"
sed -n '/^static void hxk_ls1_free_resources(/,/^}/p' $src > "$tmp/free.inc"
sed -n '/^static bool hxk_ls1_drop(/,/^}/p' $src > "$tmp/drop.inc"
sed -n '/^    if (k == HXK_PIPE_EASU && hxk_live.hybrid)/,/^        HxkStageMeta/{ /HxkStageMeta/!p; }' $src > "$tmp/stage.inc"
sed -n '/^        free(code);$/,/^        return ok;/{ /free(code)/!p; }' $src > "$tmp/again.inc"
grep -q 'hxk_spatial_compile' "$tmp/stage.inc" && grep -q 'hxk_live.linear' "$tmp/sets.inc"
grep -q 'hxk_ls1_compile' "$tmp/stage.inc" && grep -q -- '--g_f4.step' "$tmp/again.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -I"$tmp" -fsanitize=address,undefined \
    -fno-sanitize-recover=all hxk_easu_test.cpp -o "$tmp/test"
"$tmp/test"
