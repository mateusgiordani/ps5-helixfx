#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
exe=$(mktemp)
trap 'rm -f "$exe"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all "$(dirname "$0")/hxk_runtime_test.cpp" -o "$exe"
if [ "$#" -eq 0 ]; then echo "Expected one or more K packages" >&2; exit 2; fi
for package in "$@"; do "$exe" "$package"; done
