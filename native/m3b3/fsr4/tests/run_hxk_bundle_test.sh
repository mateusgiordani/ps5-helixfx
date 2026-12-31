#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all "$(dirname "$0")/hxk_bundle_test.cpp" -o "$exe"
"$exe" "$@"
echo "HXPS5K01 OK (synthetic write masks + $# packages)"
