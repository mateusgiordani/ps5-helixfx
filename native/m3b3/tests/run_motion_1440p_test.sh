#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
# Keep the reference assertions tied to the production launch checks and both MVC limits.
test "$(grep -Fc 'const uint mvc_lim = max(16u, (pc.rw * pc.rh) / 14400u);' ../mvfg.comp)" -eq 2
grep -qF 'vec2(0.75)' ../mvfg.comp
# PASS 8 writes adjacent pixels. Module 14's quadrant origin would overlap those writes.
sed -n '/^#elif PASS == 8 /,/^#elif PASS == 9 /p' ../mvfg.comp |
    grep -F 'const ivec2 o = ivec2(gl_GlobalInvocationID.xy) * 2;' >/dev/null
# Use the same production extracts, warning flags and ASan/UBSan as FSR3.
exec bash run_fsr3_prep_partition_test.sh motion_1440p_test.cpp
