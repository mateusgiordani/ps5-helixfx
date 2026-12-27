#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
    -no-pie -o "$tmp/test" hxtab_test.c
"$tmp/test" "$tmp/code"
# Decode all four GT/GX pairs. RIP-relative LEAs compute addresses only.
objdump -D -b binary -m i386:x86-64 -Mintel --no-show-raw-insn "$tmp/code" > "$tmp/dis"
awk '
    /\(bad\)|\.byte/ { exit 1 }
    /rip|eip/ { if ($2 != "lea") exit 1; lea++ }
    /PTR/ && !/PTR \[(rax|rcx|rbp|rsp|r10|r12|r13|r14)[]+-]/ { exit 1 }
    $2 == "ret" { ret++ }
    END { if (lea != 8 || ret != 8) exit 1 }
' "$tmp/dis"
echo 'PASS hxtab layout, catalog, ranges, GT/GX relocations, XO operand audit and live SysV GX (4 modes)'
