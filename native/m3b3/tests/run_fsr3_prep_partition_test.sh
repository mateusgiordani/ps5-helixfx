#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# The extracts below end at a line's end: read copies without a Windows checkout's CRs.
here=$PWD
mkdir -p "$tmp/src/fsr4"
for f in mvview.inc mvfg.inc fsr3.inc menu.inc menu_draw.h fsr4/fsr4_f4.inc; do tr -d '\r' < "$f" > "$tmp/src/$f"; done
cd "$tmp/src"
# Exercise production functions with synthetic descriptor words and worker state.
{
    sed -n '/^static inline void mv_desc_size(/,/^}/p' mvview.inc
    # g_es_fb, fg_snap_only, fg_snap_note, fg_render_size_cap and fg_render_size, as built
    sed -n '/^static bool g_es_fb = false;/,/^static void fg_set_size(/p' mvfg.inc | sed '$d'
    sed -n '/^static bool es_early(uint64_t seq)$/,/^}/p' mvfg.inc
    sed -n '/^#define FSR3_LIVE_RW /,/^static bool g_fsr3_snap_miss_said/p' fsr3.inc
    echo 'enum {'
    sed -n '/^    GEN_MOTION,/,/^static inline bool md_is_lsfg(/p' menu_draw.h
    echo 'static int run = GEN_MOTION; static int f4o_menu_run() { return run; }'
    sed -n '/^static int menu_fg_snap_only(void)$/,/^}/p; /^static int menu_f4fg_mult(void)$/,/^}/p' menu.inc
} > "$tmp/gates.inc"
# Include the decision before any pipeline recording. A recent es_early() hit
# without a copy for this frame must never authorize PSSR live views.
sed -n '/^        if (!fg_render_size_cap(words,/,/^        fg_bad_count(1,/p' fsr3.inc | sed '$d' > "$tmp/source.inc"
sed -n '/^static void fg_set_size(/,/^}/p; /^static void fg_snapshot_pass(/,/^}/p; /^static bool fg_early_matches(/,/^}/p; /^static bool fg_snap(/,/^}/p; /^static bool fg_gen_size(/,/^}/p; /^static bool fg_use_early(/,/^}/p' mvfg.inc > "$tmp/snap.inc"
sed -n '/^    if (fg_use_early(words, seq, false))$/,/^    \/\* F4q diet:/p' mvfg.inc | sed '/^    \/\* F4q diet:/,$d' > "$tmp/motion.inc"
grep -q 'fg_snap(cmd, words, seq, pc, true)' "$tmp/motion.inc"
sed -n '/^static bool es_record(/,/^}/p' mvfg.inc > "$tmp/early.inc"
sed -n '/^    const bool sized = z\[0\]/,/^    const bool diet = g_f4q_diet;/p' fsr4/fsr4_f4.inc | sed '$d' > "$tmp/launch.inc"
test -s "$tmp/source.inc"
sed -n '/^static constexpr uint32_t FG_DEFAULT_HUD/,/^}/p' mvfg.inc > "$tmp/default6.inc"
sed -n '/^    VkPipeline pipe = g_fg_pipe\[pass\];/,/^    vkCmdBindPipeline/p' mvfg.inc | sed '$d' > "$tmp/resolve.inc"
test -s "$tmp/resolve.inc"
sed -n '/^        flog(L, "mvfg: default6=/p' mvfg.inc > "$tmp/log6.inc"
sed -n '/^                const bool nd = sw_on(".*mvfg-nospec");/,/^                __atomic_store_n(&g_fg_mvfg_nospec,/p' mvfg.inc > "$tmp/live6.inc"
test -s "$tmp/log6.inc" && test -s "$tmp/live6.inc"
sed -n '/^static VkPipeline g_fg_default6\[4\]/,/^static const char \*g_fg_default6_what/p; /^static void fg_default6_free(/,/^}/p; /^static bool fg_default6_hdr(/,/^}/p; /^static void fg_default6_build(/,/^}/p' mvfg.inc > "$tmp/build6.inc"
[ "$(grep -c '^}' "$tmp/build6.inc")" -eq 3 ]
test -s "$tmp/gates.inc"
for f in 'static inline int fg_snap_only' 'static void fg_snap_note' 'static bool fg_render_size_cap' \
         'static bool es_early' 'static bool fsr3_snapshot_matches' 'static int menu_fg_snap_only' \
         'static int menu_f4fg_mult'; do
    grep -q "^$f" "$tmp/gates.inc" || { echo "gates.inc: $f not extracted" >&2; exit 1; }
done
grep -q 'fg_snap_note(false' "$tmp/source.inc" || { echo "source.inc: the else branch not extracted" >&2; exit 1; }
cd "$here"
"${CXX:-g++}" -I"$tmp" -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all "tests/${1:-fsr3_prep_partition_test.cpp}" -o "$tmp/test"
"$tmp/test"
