#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Pin the BYOF Model E + K reference even after running diagnostic builds.
set -euo pipefail
unset HX_GRAPHICS_ONLY F4_CACHE_PROFILE HX_DRIVER_DIAG F4_NT F4_NT_BINDINGS F4_NT_RCAS F4_NT_CONTROL HXW_PRIVATE HX_LEGACY_DRIVER HX_SPLIT HX_AB HX_CONTROL64
unset BYOF_OUT
export G6_FSR4_FG=1 G6_FSR4_LSFG=1 G6_LSFG_QUALITY=0 G6_HELIXSR_K_BYOF=1 HX_DEFAULT=1 HX_FAST_FMA32=1 HX_WAVE_COST=0 HX_OUTPUT_MIX=0 HX_SIMD_AB=0
# HelixFX defaults to slim. G6_EXTRAS=1 restores the full feature set. Outputs: the latest build in
# artifacts/external-f8-heap/ (BUILD-VARIANT.txt names it), and per variant in its slim/ or full/ subfolder.
case "${SLIM:-}" in
    1) export G6_EXTRAS=0 ;;
    0) export G6_EXTRAS=1 ;;
    "") export G6_EXTRAS=${G6_EXTRAS:-0} ;;
    *) echo "SLIM must be 0 or 1" >&2; exit 2 ;;
esac
exec bash "$(dirname "$(realpath "$0")")/build_external_f8.sh"
