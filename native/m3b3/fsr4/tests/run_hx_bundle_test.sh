#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# Mirror the canonical wave_default.py header profile for wave32 fixtures.
if (( $# )); then
    sed 's/h.flags != (HX_BUNDLE_FLAG_WAVE64 | HX_BUNDLE_FLAG_MVLO)/(& \&\& h.flags != 6u)/' "$HERE/../hx_bundle.h" > "$T/hx_bundle.h"
else
    cp "$HERE/../hx_bundle.h" "$T/hx_bundle.h"
fi
sed 's|../hx_bundle.h|hx_bundle.h|' "$HERE/hx_bundle_test.cpp" > "$T/test.cpp"
c++ -std=c++17 -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror "$T/test.cpp" -o "$T/hx_bundle_test"
"$T/hx_bundle_test" "$@"
