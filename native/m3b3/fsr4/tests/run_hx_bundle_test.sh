#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
c++ -std=c++17 -O2 -Wall -Wextra -Werror "$HERE/hx_bundle_test.cpp" -o "$T/hx_bundle_test"
"$T/hx_bundle_test"
