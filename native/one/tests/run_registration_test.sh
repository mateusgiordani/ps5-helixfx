#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Stand in for the linker symbols with a mutable test module.
sed '/^extern const unsigned char _binary_vk_bin_/d' checks.inc > "$tmp/verify.inc"
for e in 0 1; do
"${CC:-cc}" -DEXTRAS_UNDER_TEST=$e -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -I. -I../m2r -I"$tmp" \
    tests/registration_test.c -o "$tmp/test"
"$tmp/test"
done
