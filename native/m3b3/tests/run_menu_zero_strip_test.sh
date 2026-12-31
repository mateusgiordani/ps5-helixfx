#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of the opt-in overlay sizes and the native tab's module half (menu_zero_strip.h, hxtab_sync.h,
# hxtab_menu.inc) with the functions of menu.inc that use them, ASan + UBSan. Needs AVX2.
#   bash native/m3b3/tests/run_menu_zero_strip_test.sh
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
m3="$here/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tr -d '\r' < "$m3/menu.inc" > "$tmp/menu.inc"
cut_range() { # from a line that starts with $1 to the first line that is $2; both must be there
    awk -v a="$1" -v b="$2" 'index($0, a) == 1 && !on && !done { on = 1 } on { print } on && $0 == b { on = 0; done = 1 }
        END { if (!done) exit 1 }' "$tmp/menu.inc" || { echo "FAIL: menu.inc has no \"$1\"" >&2; exit 1; }
}
{
    grep -E '^#define MB_[A-Z0-9]+ 0x' "$tmp/menu.inc" # the pad's buttons
    cut_range 'static void menu_note(' '}'
    cut_range 'static inline bool menu_fast_allowed(' '}'
    cut_range 'static bool menu_stats_on(void)' '}'
    cut_range 'static bool menu_note_on(void)' '}'
    cut_range 'static void menu_commit(' '}'
    echo '#include "hxtab_menu.inc"'
    cut_range 'struct menu_pic' '#define MENU_CV_BYTES ((size_t)MB_W * MENU_BAND * 8u)'
    awk '/^#define MENU_COL_BYTES/ { on = 1 } /^\/\* ---- the stats overlay.s sensors/ { on = 0 } on' "$tmp/menu.inc"
    cut_range 'static void menu_strip_draw(' '}'
    cut_range 'static void menu_overlay_restore(' '}'
    cut_range 'static uint32_t g_menu_last_layers' 'static uint32_t g_menu_last_layers = 0;'
    cut_range 'static void menu_strip_copy(' '}'
    cut_range 'static void menu_frame_copy(' '}'
} > "$tmp/menu_cut.inc"
# menu_input from the pressed button on an ordinary row to its end (the commit)
awk '/^static void menu_input\(/ { f = 1 } f && /^    const int d = \(pressed/ { on = 1 } on { print } on && /^}/ { done = 1; exit }
    END { exit !done }' "$tmp/menu.inc" > "$tmp/menu_pick.inc" || { echo "FAIL: menu_input's pick" >&2; exit 1; }
grep -q '^#include "menu_commit.inc"' "$tmp/menu_pick.inc"
build() { # features, output, extra include folder first
${CXX:-g++} "${@:3}" -DG6_NATIVE_TAB=1 -DG6_HX_FAST=$1 -DG6_HX_DF=$1 -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable \
    -Wno-unused-but-set-variable -Wno-volatile -Wno-missing-field-initializers -fsanitize=address,undefined -fno-sanitize-recover=all -I"$tmp" -I"$m3" \
    -o "$2" "$here/menu_zero_strip_test.cpp"
}
for features in 0 1; do
    build $features "$tmp/test"
    "$tmp/test"
done
# without the commit's last three lines both paths must fail (v1.5-rc0's first build shipped like that)
mkdir "$tmp/cut"
tr -d '\r' < "$m3/menu_commit.inc" | sed '/^    g_menu_values++;$/d; /^    g_menu_pick_t = now;/d; /^    menu_refresh();$/d' > "$tmp/cut/menu_commit.inc"
[ $(($(wc -l < "$m3/menu_commit.inc") - $(wc -l < "$tmp/cut/menu_commit.inc"))) = 3 ]
build 1 "$tmp/mutant" -I"$tmp/cut"
for path in pick tab; do
    if out=$("$tmp/mutant" $path 2>&1); then echo "FAIL: $path passes without the commit" >&2; exit 1; fi
    case "$out" in *"the worker writes it"*|*"changed but not committed"*) echo "PASS mutation ($path): ${out##*$'\n'}" ;; *) echo "FAIL: $path: $out" >&2; exit 1 ;; esac
done
# the wiring this test cannot run: the slim overlay ignores the shortcut before it can open the menu, and the build
# copies the new files
awk '/^static void menu_input\(/ { f = 1 } f && /if \(menu_mode\(\) != MZS_BASE\)/ { a = NR } f && /g_menu_open = !g_menu_open;/ { b = NR; exit }
    END { exit !(a && b && a < b) }' "$tmp/menu.inc" || { echo "FAIL: menu_input opens without a picture" >&2; exit 1; }
for f in menu_commit.inc menu_zero_strip.h hxtab_sync.h hxtab_menu.inc; do grep -q "cp \"\$M3/$f\" /tmp/$f" "$m3/setup.sh"; done
echo 'PASS menu_zero_strip wiring'
