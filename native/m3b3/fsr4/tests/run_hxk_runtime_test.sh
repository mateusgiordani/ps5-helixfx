#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
tmp=$(mktemp -d)
exe="$tmp/test"
trap 'rm -rf "$tmp"' EXIT
sed -n '/^static constexpr int HXK_BYOF_PAIRS/p; /^struct HxkByofPair/,/^#define HXK_RG16_FLAG/p; /^static void hxk_f4_probe(/,/^}/p; /^static unsigned hxk_input_mask(/,/^}/p' \
    "$(dirname "$0")/../helixsr_k_f4.inc" > "$tmp/probe.inc"
{
    sed -n '/^struct HxkBinding/,/^};/p; /^struct HxkStageMeta/,/^};/p' "$(dirname "$0")/../hx_finish.inc"
    sed -n '/^static bool hxk_f4_reflect_spv(/,/^}/p' "$(dirname "$0")/../helixsr_k_f4.inc"
} > "$tmp/reflect.inc"
"${CXX:-g++}" -I"$tmp" -std=c++17 -Wall -Wextra -Werror -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all "$(dirname "$0")/hxk_runtime_test.cpp" -o "$exe"
if [ "$#" -eq 0 ]; then echo "Expected one or more K packages" >&2; exit 2; fi
"$exe" "$@"
