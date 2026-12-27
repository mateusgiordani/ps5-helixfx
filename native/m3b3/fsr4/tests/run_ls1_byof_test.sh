#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Synthetic HXLS1001 packs under ASan and UBSan. Optional argument: the user's own ls1.pack.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d /tmp/hxls1.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
(
    cd "$here/../../../../tools/helixsr-byof"
    python3 -B -c 'import sys, pathlib, test_pack_ls1 as t; t.fixtures(pathlib.Path(sys.argv[1]))' "$tmp/packs"
)
"${CXX:-g++}" -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$here/ls1_byof_test.cpp" -o "$tmp/test"
"$tmp/test" "$tmp/packs" "$@"
