#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of the native tab's installer and mailbox (hxtab_bridge.h, ../../m3b3/hxtab_sync.h), ASan + UBSan.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
${CC:-gcc} -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
    -fno-sanitize-recover=all -pthread -o "$tmp/test" hxtab_bridge_test.c
"$tmp/test"
${CC:-gcc} -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
    -fno-sanitize-recover=all -o "$tmp/live" hxtab_live_test.c
for mode in off none two unreadable cave other original; do "$tmp/live" "$mode"; done
# not armed: the payload passes no evidence, so nothing but the mailbox can be written (hxtab_live.inc)
grep -q 'ops = {&pid, nt_rd, nt_wr, NULL, NULL, NULL}' ../hxtab_live.inc
grep -q '\.exclusive = 0' ../hxtab_live.inc
echo 'PASS the payload side is not armed'
