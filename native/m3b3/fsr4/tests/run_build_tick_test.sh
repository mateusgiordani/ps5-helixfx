#!/bin/bash
# The build steps a worker tick runs (fsr4_f4.inc f4_build_tick).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
tr -d '\r' < "$HERE/../fsr4_f4.inc" | awk '/^#define F4_BUILD_NS/{on=1} /^\/\* the descriptors a block may be built for/{on=0} on' > "$T/tick.inc"
grep -q 'static void f4_build_tick' "$T/tick.inc"
"${CXX:-g++}" -std=c++20 -O1 -Wall -Wextra -Wno-unused-function -I"$T" "$HERE/build_tick_test.cpp" -o "$T/t"
cd "$T"; ./t
