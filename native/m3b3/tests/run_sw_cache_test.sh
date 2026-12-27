#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -O1 -g -no-pie -fsanitize=address,undefined \
    -fno-sanitize-recover=all "$here/sw_cache_test.cpp" -o test
./test
