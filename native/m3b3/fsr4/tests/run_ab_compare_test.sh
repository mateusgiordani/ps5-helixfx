#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# The warm hold, the compare button, the Upscaler row's wait and the one-reset hold (fsr4/ab_compare.h), and the
# console code that uses them, cut out of fsr4_f4.inc and upscale_live.inc.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tr -d '\r' < "$here/../../upscale_live.inc" | sed -n '/^static uint32_t ul_switch_mode(void)/,/^}/p' > "$tmp/switch_mode.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" |
    sed -n '/^static int f4_picked_mode()/,/^}/p; /^static int f4_selected_mode()/,/^}/p; /^static bool f4_handoff(/,/^}/p; /^static bool f4_hold_fg_waits(/,/^}/p; /^static bool f4_taa_warming(/,/^}/p' > "$tmp/mode.inc"
grep -q ab_one_reset_wait "$tmp/switch_mode.inc"
for f in f4_picked_mode f4_selected_mode f4_handoff f4_hold_fg_waits f4_taa_warming; do grep -q "$f(" "$tmp/mode.inc"; done
"${CXX:-g++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
    -fno-sanitize-recover=all -I"$tmp" "$here/ab_compare_test.cpp" -o "$tmp/test"
"$tmp/test"
