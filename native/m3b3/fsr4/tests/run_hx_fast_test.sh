#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of HELIXSR E FAST (fsr4/hx_fast.inc, hx_finish.inc in helixsr_byof.inc) against a recording stub driver, under
# ASan + UBSan. hx_fast_test.cpp says what it checks. The runtime's text is the tree's own: the .inc files whole, and the
# rows, the build steps and the pool's size from fsr4_f4.inc.
#   bash native/m3b3/fsr4/tests/run_hx_fast_test.sh [model-e-*.hxbin ...]
#   HX_BASE_FSR4=<another tree's native/m3b3/fsr4>: HELIXSR E's trace is compared with that tree's too
# Without packs only the menu's half runs. Needs the Vulkan headers (HX_VK_INCLUDE, default
# artifacts/PS5SX2/3rdparty/vulkan/include). Everything is built in a private temporary directory.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../../../.." && pwd)"
V="${HX_VK_INCLUDE:-$REPO/artifacts/PS5SX2/3rdparty/vulkan/include}"
[ -f "$V/vulkan/vulkan.h" ] || { echo "run_hx_fast_test.sh: no Vulkan headers at $V (set HX_VK_INCLUDE)" >&2; exit 2; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
CXX=${CXX:-c++}
FLAGS="-std=c++20 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Wno-unused-function
       -Wno-missing-field-initializers -Wno-format-truncation"
# one tree's runtime as the test's includes: $1 its fsr4 folder, $2 the output folder
stage() {
    mkdir -p "$2"
    python3 - "$1" "$2" <<'PY'
import os, re, sys
src, out = sys.argv[1:3]
def text(n):
    return open(os.path.join(src, n), encoding='utf-8').read().replace('\r\n', '\n')
def put(n, s):
    open(os.path.join(out, n), 'w', encoding='utf-8', newline='\n').write(s)
for n in ('hx_bundle.h', 'hxk_bundle.h', 'f4_stream.h', 'hxk_easu_spv.h', 'hxk_ls1_spv.h', 'hxk_spatial_spv.h', 'hx_df.inc',
          'hx_finish.inc', 'hx_fast.inc', 'helixsr_byof.inc', '../spv_inflate.h'):
    if not os.path.exists(os.path.join(src, n)):
        continue # an older tree
    s = text(n)
    if n == 'hx_bundle.h': # the canonical wave32 packs carry header flags 6 (as run_hx_bundle_test.sh with packs)
        s, k = re.subn(r'h\.flags != \(HX_BUNDLE_FLAG_WAVE64 \| HX_BUNDLE_FLAG_MVLO\)', r'(\g<0> && h.flags != 6u)', s)
        assert k == 1, 'hx_bundle.h: the flags check'
    if n == 'helixsr_byof.inc': # the packs' folder is the test's
        s, k = re.subn(r'#define HX_BYOF_DIR "[^"]*"', 'static char HX_BYOF_DIR[256];', s)
        assert k == 1, 'helixsr_byof.inc: HX_BYOF_DIR'
    put(os.path.basename(n), s)
f = text('fsr4_f4.inc')
def fn(head):
    m = re.search(r'^' + re.escape(head) + r'\n\{.*?^\}\n', f, re.S | re.M)
    assert m, head
    return m.group(0)
fam = re.search(r'^static inline constexpr bool f4_fam_e\(int f\).*?\n(?:static inline constexpr bool f4_fam_k\(int f\).*?\n)', f, re.M)
put('families.inc', fam.group(0) + fn('static inline constexpr int f4_e_pair(int v)') if fam else '')
rows = fn('static int f4_build_steps(const f4_variant &V)') + fn('static void hx_byof_init_variants(void)')
rows += fn('static uint64_t f4_variant_pool_bytes(int v)')
if 'static bool f4_pool_ensure_need(int v' in f:
    rows += fn('static bool f4_pool_ensure(int v)')
else: # an older tree: the same request, made there and then
    rows += 'static bool f4_pool_ensure(int v) { return f4_pool_ensure_need(v, f4_variant_pool_bytes(v)); }\n'
if 'static bool f4_pool_ensure_e(int v)\n{' in f:
    rows += '#if G6_HX_DF\n' + fn('static bool f4_pool_ensure_e(int v)') + '#endif\n'
step = re.search(r'^static void f4_build_step\(void\)\n\{.*?(?=^#if G6_HELIXSR_K_BYOF\n    else if )', f, re.S | re.M)
assert step, 'f4_build_step: Model E'
put('steps.inc', rows + step.group(0) + '#endif\n}\n')
PY
    cp "$HERE/hx_fast_ls1_stub.h" "$2/ls1_byof.h"
    : > "$2/hx_df_spv.h" # its pipeline is the runtime's start-up's, not a chain's: run_hx_df_test.sh compiles it
}
stage "$HERE/.." "$T/src"

# 1. the menu's half: the presets' names, the switches written and read back, from menu.inc's own lines
python3 - "$HERE/../../menu.inc" "$T/menu_part.inc" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read().replace('\r\n', '\n')
from pathlib import Path
s += Path(sys.argv[1]).with_name("menu_preset.h").read_text(encoding="utf8")
def cut(a, b, end=True):
    i = s.index(a)
    j = s.index(b, i)
    return s[i:j + (len(b) if end else 0)]
live = re.search(r'#if G6_HX_FAST\n(#define MENU_UPS_FAST[^\n]*\n).*?(#define MENU_UPS_LIVE\(v\)[^\n]*\n)', s, re.S)
out = live.group(1) + live.group(2) + cut('#define MP_MAXNAMES ', '\n')
out += cut('struct mp_key\n{', '\n};\n') + cut('static const mp_key MP_KEYS[] = {', '\n};\n')
out += 'static void read_switches()\n{\n' + cut('    g_ival[IT_UPSCALER] = flag_on("upscaler-taa")', '\n')
out += cut('    if (g_ival[IT_UPSCALER] == UPS_TAA && flag_on("upscaler-helixsr-k-hybrid"))', '#if G6_HX_FAST', False)[:-len('#endif\n')]
out += cut('    if (g_ival[IT_UPSCALER] == UPS_TAA && flag_on("upscaler-helixsr-fast"))', '#endif', False)
out += cut('    if (g_ival[IT_UPSCALER] == UPS_TAA && flag_on("upscaler-helixsr"))', '#if G6_HELIXSR_BYOF_ONLY', False)
out += cut('    g_ival[IT_HXE_FINISH] =', ';\n') + cut('    g_ival[IT_HXK_FINISH] =', ';\n') + '}\n'
out += 'static void write_switches()\n{\n' + cut('        flag_set("upscaler-taa", MENU_UPS_LIVE', '\n')
out += cut('        flag_set("upscaler-helixsr-k-hybrid"', '#if G6_HX_STABILITY', False).replace('#endif\n', '').replace('#if G6_HX_FAST\n', '')
out += cut('    flag_set("hxk-finish-easu"', '#endif', False) + cut('    flag_set("hx-fast-finish-lanczos"', '#endif', False) + '}\n'
out += cut('#define MP_NKEYS ', '\n') + cut('#define MP_AUTO_VAL ', '\n') + cut('#define MP_DIR ', '\n')
out += cut('struct mp_preset\n{', '\n};\n') + cut('static void mp_set_name(', '\n    return set > 0;\n}\n')
out += 'static void save_preset(mp_preset &p) {\n    int o = 0;\n'
out += cut('    for (int k = 0; k < MP_NKEYS && o < (int)sizeof(text); k++)', '\n    }\n') + '}\n'
open(sys.argv[2], 'w', newline='\n').write(out)
PY
$CXX $FLAGS -mavx2 -DHX_FAST_MENU -DG6_FSR4_F4=1 -DG6_HELIXSR_BYOF=1 -DG6_HELIXSR_K_BYOF=1 -DG6_HX_DF=1 -I"$T" \
    -I"$HERE/../.." "$HERE/hx_fast_test.cpp" -o "$T/menu"
"$T/menu"
(($#)) || { echo "hx_fast_test: no packs given - the runtime's half did not run"; exit 0; }

# 2. the runtime: with E FAST, without it, and (HX_BASE_FSR4) another tree's
build() { $CXX $FLAGS "${@:3}" -I"$2" -I"$V" "$HERE/hx_fast_test.cpp" -o "$T/$1"; }
build fast "$T/src" -DG6_HX_FAST=1 -DG6_HX_DF=1
build plain "$T/src" -DG6_HX_FAST=0 -DG6_HX_DF=1
build fast_nodf "$T/src" -DG6_HX_FAST=1 -DG6_HX_DF=0
if [ -n "${HX_BASE_FSR4:-}" ]; then
    stage "$HX_BASE_FSR4" "$T/src_old"
    build old "$T/src_old" -DG6_HX_FAST=0 -DG6_HX_DF=0
fi
same() { # $1, $2: two traces; $3 what they are
    cmp "$1" "$2"
    echo "  HELIXSR E, $3: the same $(wc -l < "$1") driver calls, sha256 $(sha256sum < "$1" | cut -c1-16)"
}
n=0
what=failures # for the first folder: they follow from the packs' tables, the same in all
for d in $(printf '%s\n' "$@" | xargs -d '\n' -n1 dirname | sort -u); do
    P="$T/packs$n"
    n=$((n + 1))
    mkdir -p "$P"
    for f in "$@"; do
        [ "$(dirname "$f")" = "$d" ] || continue
        cp "$f" "$P/model-e-$(basename "$f" .hxbin | grep -oE '[0-9]+x[0-9]+-[0-9]+x[0-9]+$').hxbin"
    done
    echo "packs of $(basename "$d"): $(ls "$P" | wc -l)"
    "$T/fast" trace "$P" "$T/a.txt"
    "$T/plain" trace "$P" "$T/b.txt"
    same "$T/a.txt" "$T/b.txt" "with E FAST in the build and without it"
    if [ -x "$T/old" ]; then
        "$T/fast_nodf" trace "$P" "$T/a.txt"
        "$T/old" trace "$P" "$T/b.txt"
        same "$T/a.txt" "$T/b.txt" "this tree and HX_BASE_FSR4 (no dark-spot fix in either)"
    fi
    "$T/fast" $what "$P"
    "$T/fast_nodf" $what "$P"
    what=check
done
