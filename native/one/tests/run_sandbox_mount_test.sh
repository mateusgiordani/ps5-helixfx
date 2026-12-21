#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of native/one/sandbox_mount.h (dynamic sandbox discovery, coexistence, path safety, state file).
#   bash native/one/tests/run_sandbox_mount_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CC=${CC:-cc}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CC" -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -o "$B/sandbox_mount_test" \
  "$HERE/sandbox_mount_test.c"
"$B/sandbox_mount_test"
