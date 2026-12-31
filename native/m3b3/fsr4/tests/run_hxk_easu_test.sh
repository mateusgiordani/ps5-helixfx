#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Run the shader's final gain and clamp on achromatic edges (dot with Y is identity).
tr -d '\r' < ../hxk_cr_sharp.comp > "$tmp/sharp.comp"
sed -n '/^    float gain=/,/^    r=clamp/p' "$tmp/sharp.comp" |
    sed 's/dot(hi-lo,Y)/(hi-lo)/;s/dot(hi+lo,Y)/(hi+lo)/' > "$tmp/sharp.inc"
grep -q 'r=clamp' "$tmp/sharp.inc"
# Its four texels, whatever the shader does to them after the fetch: raw[0..3] stands for the fetches.
sed -n 's/^    vec3 \([A-D]\)=\(.*\)$/\1 \2/p' "$tmp/sharp.comp" | awk '{ v = $1; sub(/^[A-D] /, "")
    sub(/texelFetch\(src,clamp\(k[^;]*pc\.inSize-1\),0\)\.rgb/, "raw[" NR-1 "]"); print "const double " v "=" $0 }' > "$tmp/texels.inc"
[ "$(grep -c 'raw\[' "$tmp/texels.inc")" -eq 4 ]
sed -n '/^static int hxk_f4_record_slot(/,/^}/p' ../helixsr_k_f4.inc > "$tmp/record.inc"
sed -n '/^#define MD_FIN_LS1 /p; /^static inline int md_k_input(/,/^}/p' ../../menu_draw.h > "$tmp/sizes.inc"
# Exercise live menu read, selection, refresh and write, including restart defaults.
tr -d '\r' < ../../menu.inc > "$tmp/menu.inc"
{
    sed -n '/^static int menu_render_launch_top(void)$/,/^}/p' "$tmp/menu.inc"
    sed -n '/^static int menu_k_shown/,/^}/p; /^static int menu_k_inputs()/,/^}/p; /^static bool menu_k_allowed(/,/^}/p; /^static bool menu_k_sizes()/,/^}/p; /^static void menu_render_write(/,/^}/p' "$tmp/menu.inc"
    echo 'static void read_finish() {'
    sed -n '/g_ival\[IT_HXK_FINISH\] = flag_on/,/;/p' "$tmp/menu.inc"
    echo '}'
    echo 'static void write_finish() {'
    sed -n '/flag_set(.*g_ival\[IT_HXK_FINISH\]/p' "$tmp/menu.inc"
    echo '}'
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
fin=$tmp/fin.inc
tr -d '\r' < ../hx_finish.inc > "$fin"
{
    sed -n '/^enum HxFinishKind/,/^static const char \*const HX_FIN_NAMES/p; /^struct hx_finish_pass/,/^};/p; /^struct hx_finish$/,/^};/p' "$fin"
} > "$tmp/types.inc"
sed -n '/^#define HXK_LS1_FLAG/,/^}/p' "$fin" > "$tmp/pick.inc"
sed -n '/^#define HXK_FIN_EASU_FLAG/,/^#define HXK_BYOF_FLAG/{ /HXK_BYOF_FLAG/!p; }' $src >> "$tmp/pick.inc"
sed -n '/^static bool hxk_ls1_drop(/,/^}/p' $src > "$tmp/drop.inc"
sed -n '/^    if (k == HXK_PIPE_EASU && hxk_live.hybrid)/,/^    }/p' $src > "$tmp/stage.inc"
sed -n '/^    if (hxk_live.hybrid)$/,/^    }$/p' $src > "$tmp/sets.inc"
sed -n '/^static void hx_finish_begin(/,/^}/p; /^static void hx_finish_free_pass(/,/^}/p; /^static void hx_finish_ls1_free(/,/^}/p; /^static void hx_finish_free(/,/^}/p' "$fin" > "$tmp/free.inc"
sed -n '/^enum HxFinishStep/,/^};/p; /^static HxFinishStep hx_finish_compile(/,/^}/p' "$fin" > "$tmp/compile.inc"
sed -n '/^static bool hx_finish_sets(/,/^}/p; /^static const char \*hx_finish_name(/,/^}/p' "$fin" > "$tmp/finish_sets.inc"
sed -n '/^static int hx_finish_kind(/,/^}/p; /^static int hx_finish_record(/,/^}/p' "$fin" > "$tmp/finish_record.inc"
grep -q 'hx_finish_spatial_compile' "$tmp/compile.inc" && grep -q 'f.linear' "$tmp/finish_sets.inc"
grep -q 'hx_finish_compile' "$tmp/stage.inc" && grep -q -- '--g_f4.step' "$tmp/stage.inc"
grep -q 'hx_finish_sets' "$tmp/sets.inc" && grep -q 'vkCmdPushConstants' "$tmp/finish_record.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -I"$tmp" -fsanitize=address,undefined \
    -fno-sanitize-recover=all hxk_easu_test.cpp -o "$tmp/test"
"$tmp/test"
