#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Exercise the actual model selection and state switch, with a fake render thread and GPU.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^static void f4_tick\(void\)/ {tick=1}
tick && /const int mode =/ {on=1}
tick && /f4_key K;/ {on=0}
tick && /^    int want = -1;/ {on=1}
tick && /^}/ {exit}
on' > "$t/select.inc"
grep -q F4P_DRAINING "$t/select.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^static bool f4_load_note\(int family,.*\)$/ {on=1}
on {print}
on && /^}/ {exit}' > "$t/note.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" | awk '
/^            if \(!code\)$/ {on=1}
on && /g_f4.step\+\+/ {exit}
on {print}' > "$t/compile.inc"
grep -q f4_pipeline "$t/compile.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Wno-unused-function -I"$t" "$here/model_switch_test.cpp" -o "$t/test"
cd "$t"
./test
