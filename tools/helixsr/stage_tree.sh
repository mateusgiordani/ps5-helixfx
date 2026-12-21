#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Snapshot build inputs from the working tree, including new sources before commit.
set -euo pipefail
dst=$(realpath "${1:?pass an empty staging directory}")
[[ -d "$dst" && -z $(ls -A "$dst") ]] || exit 2
cd "$(dirname "$(realpath "$0")")/../.."
test -f native/m3b3/fsr4/f4_stream.h
git ls-files -z --cached --others --exclude-standard -- native driver toolchain patches third_party tools rd |
    tar -c --null -T - | tar -x -C "$dst"
cd "$dst"
find native toolchain driver -type f \( -name '*.sh' -o -name '*.py' -o -name '*.inc' -o -name '*.h' -o -name '*.cpp' -o -name '*.c' -o -name '*.map' -o -name '*.ld' \) -exec sed -i 's/\r$//' {} +
