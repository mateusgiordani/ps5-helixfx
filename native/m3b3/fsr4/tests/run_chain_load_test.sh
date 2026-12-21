#!/bin/bash
# A HelixSR bundle read in parts (its tables are not 8-aligned in the file, as ever: alignment is not checked). Optional arguments: real .hxbin files (absolute paths), checked byte for byte too.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
tr -d '\r' < "$HERE/../helixsr_byof.inc" | awk '/^\/\* probed_vram:/{on=1} /^static bool hx_byof_resources/{on=0} on' > "$T/loader.inc"
grep -q hx_byof_spirv "$T/loader.inc"
"${CXX:-g++}" -std=c++20 -pthread -O1 -g -Wall -Wextra -Wno-unused-function -fsanitize=address,undefined -fno-sanitize=alignment -fno-sanitize-recover=all \
    -I"$T" "$HERE/chain_load_test.cpp" -o "$T/t"
cd "$T"; ./t "$@"
