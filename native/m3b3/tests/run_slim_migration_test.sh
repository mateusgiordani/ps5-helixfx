#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
b=$(mktemp -d)
trap 'rm -rf "$b"' EXIT
mkdir "$b/data"
"${CXX:-c++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -mavx2 \
    -DG6_EXTRAS=0 -DG6_FSR4_F4=1 -DG6_FSR3=1 -DG6_FSR4_LSFG=1 -DG6_HELIXSR_K_BYOF=1 -DG6_HELIXSR_BYOF=1 -DG6_HX_DF=1 \
    -fsanitize=address,undefined -fno-sanitize-recover=all slim_migration_test.cpp -o "$b/test"
"$b/test" "$b/data"
