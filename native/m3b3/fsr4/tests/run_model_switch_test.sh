#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Exercise the actual model selection and state switch, with a fake render thread and GPU.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^static void f4_tick\(void\)/ {tick=1}
tick && !on && /^#if G6_HELIXSR_K_BYOF/ {on=1}
tick && /f4_key K;/ {on=0}
tick && /^    int want = -1;/ {on=1}
tick && /^}/ {exit}
on' > "$t/select.inc"
sed -n '/^struct f4_retry/,/^static f4_retry f4_wait/p; /^static bool f4_later_label(/,/^}/p; /^static bool f4_retired(/,/^}/p' "$here/../fsr4_f4.inc" > "$t/retire.inc"
sed -n '/^static bool f4_taa_warming(/,/^}/p; /^static void f4q_reset_hold(/,/^}/p; /^static uint64_t f4_selected_bytes(/,/^}/p' "$here/../fsr4_f4.inc" > "$t/policy.inc"
sed -n '/^static volatile bool g_es_live_block/,/^static void es_live_resume/{ /^static void es_live_resume/!p; }' "$here/../../mvfg.inc" > "$t/es.inc"
{
    sed -n '/^static inline constexpr bool f4_fam_/p' "$here/../fsr4_f4.inc"
    sed -n '/^static bool hx_fast_changed(/,/^}/p' "$here/../hx_fast.inc"
} > "$t/families.inc"
grep -q 'hx_fast_rows' "$t/select.inc" && grep -q 'hx_fast_changed(mode)' "$t/select.inc"
grep -q F4P_DRAINING "$t/select.inc"
grep -q 'hxk_tiled = hxk_requested_tiled' "$t/select.inc"
grep -q 'hxk_ls1 = hxk_requested_ls1' "$t/select.inc"
sed -n '/^enum HxFinishKind/,/^};/p' "$here/../hx_finish.inc" > "$t/finish.inc"
sed -n '/^static bool hxk_format_changed(/,/^}/p' "$here/../helixsr_k_f4.inc" > "$t/format.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^static bool f4_load_note\(int family,.*\)$/ {on=1}
on {print}
on && /^}/ {exit}' > "$t/note.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^            if \(!code\)$/ {on=1}
on && /g_f4.step\+\+/ {exit}
on {print}' > "$t/compile.inc"
grep -q f4_pipeline "$t/compile.inc"
"${CXX:-g++}" -std=c++17 -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wno-unused-function -I"$t" "$here/model_switch_test.cpp" -o "$t/test"
cd "$t"
./test
