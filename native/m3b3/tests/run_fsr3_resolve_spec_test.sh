#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 pack_spv.py fsr3_spv_f4s.h "$tmp/packed.h"
sed -n '/^static VkPipeline g_fsr3_pipe\[/,/^static VkDescriptorSetLayout g_fsr3_dsl\[/p
        /^static bool fsr3_pass(/,/^}/p
        /^static VkPipeline fsr3_pipe_for(/,/^}/p' fsr3.inc > "$tmp/production.inc"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -Wno-missing-field-initializers \
    -I. -I"$tmp" -I"${VK_INCLUDE:-/usr/include}" -O1 -fsanitize=address,undefined \
    tests/fsr3_resolve_spec_test.cpp -o "$tmp/test"
"$tmp/test"
