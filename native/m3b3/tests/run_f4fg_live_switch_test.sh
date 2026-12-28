#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static bool f5_out_4k(/,/^}/p' "$here/../fsr4/fsr4_f4s.inc" > "$tmp/preflight.inc"
sed -n '/^static bool f4t_preflight(/,/^}/p' "$here/../fsr4/fsr4_f4t.inc" >> "$tmp/preflight.inc"
"${CXX:-g++}" -I"$tmp" -std=c++20 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all "$here/f4fg_live_switch_test.cpp" -o "$tmp/test"
"$tmp/test"
