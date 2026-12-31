#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Host test of Prism5's FSR 3.1.6 chain (fsr4/prism5_fsr31.inc) against a stub driver, under ASan + UBSan.
# prism5_fsr31_test.cpp says what it checks. The chain's file is compiled whole; its hooks are cut from fsr4_f4.inc.
#   bash native/m3b3/fsr4/tests/run_prism5_fsr31_test.sh
# Needs the Vulkan headers (HX_VK_INCLUDE, default artifacts/PS5SX2/3rdparty/vulkan/include), and spirv-val on the PATH:
# without it the shaders' bytes and interfaces are still checked and the script says that spirv-val did not run.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../../../.." && pwd)"
V="${HX_VK_INCLUDE:-$REPO/artifacts/PS5SX2/3rdparty/vulkan/include}"
[ -f "$V/vulkan/vulkan.h" ] || { echo "run_prism5_fsr31_test.sh: no Vulkan headers at $V (set HX_VK_INCLUDE)" >&2; exit 2; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
CXX=${CXX:-c++}
python3 - "$HERE/.." "$T" <<'PY'
import os, re, sys
src, out = sys.argv[1:3]
def text(n):
    return open(os.path.join(src, n), encoding='utf-8').read().replace('\r\n', '\n')
def put(n, s):
    open(os.path.join(out, n), 'w', encoding='utf-8', newline='\n').write(s)
for n in ('prism5_fsr31.inc', 'prism5_fsr31_spv.h', '../spv_inflate.h'):
    put(os.path.basename(n), text(n))
h = text('hx_finish.inc') # the finish passes' compile and descriptor helpers, without the passes themselves
def cut(s, head, tail='\n}\n'):
    i = s.index(head)
    return s[i:s.index(tail, i) + len(tail)]
put('finish_part.inc', cut(h, 'struct HxkBinding\n', '\n};\n') + cut(h, 'struct HxkStageMeta\n', '\n};\n') +
    cut(h, 'static bool hxk_f4_compile_to(') + cut(h, 'static void hxk_f4_wbuf(') + cut(h, 'static void hxk_f4_wimg('))
f = text('fsr4_f4.inc')
def fn(head):
    m = re.search(r'^' + re.escape(head) + r'[^\n]*\n\{.*?^\}\n', f, re.S | re.M)
    assert m, head
    return m.group(0)
fam = re.search(r'^static inline constexpr bool f4_fam_e\(int f\).*?^static constexpr int F4_P5_AT[^\n]*\n#endif\n', f, re.S | re.M)
assert fam, 'the families'
frame = re.search(r'^struct P5Frame\n\{.*?^\};\n', f, re.S | re.M)
assert frame, 'P5Frame'
put('families.inc', fam.group(0) + frame.group(0))
# Exercise the actual selection and phase switch at the end of the worker tick.
start = f.index('    int want = -1;', f.index('/* the chain this moment asks for:'))
end = f.index('\n}\n', start)
put('worker.inc', cut(text('f4_load.h'), 'static bool f4_build_wanted(') +
    '#define f4_build_slot worker_slot\n' + fn('static void f4_fill(') + '#undef f4_build_slot\n' +
    fn('static bool f4_later_label(') + fn('static bool f4_retired(') +
    'static void worker(int mode, const f4_key &K)\n{\n'
    '    const bool flag = mode != 0, have = true;\n'
    '    const uint64_t call = ++g_f4c.calls;\n' + f[start:end] + '\n}\n')
put('hooks.inc', fn('static void f4_pool_reclaim(') + fn('static void f4_pool_reclaim_pending(') +
    fn('static void f4_pipeline_destroy(int k)') + fn('static uint64_t f4_variant_pool_bytes(int v)') +
    fn('static void f4_pool_release(const char *why)') + fn('static bool f4_pool_ensure_need(int v, uint64_t need)') +
    fn('static void f4_variant_destroy(void)') + fn('static int f4_build_steps(const f4_variant &V)') +
    fn('static bool f4_is_barrier(const uint32_t *w)') + fn('static bool f4_build_slot(uint64_t seq, const f4_key &K)') +
    fn('static bool f4_has_pair(int family,') + fn('static int f4_picked_mode()'))
# the render thread's reset rule, as a function of what it reads
r = re.search(r'^        const uint64_t gap = call - g_f4_last_call;.*?(?=^#if G6_HELIXSR_BYOF\n)', f, re.S | re.M)
s = re.search(r'^        const bool p5 = f4_fam_p5.*?(?=^#endif\n)', f, re.S | re.M)
q = re.search(r'^        const bool hx_cut_or_gap = .*?(?=^#else\n        const bool reset = )', f, re.S | re.M)
assert r and s and q, 'f4_apply_after: the reset rule'
put('reset_rule.inc', r.group(0) + s.group(0) + q.group(0))
PY
$CXX -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Wno-unused-function \
    -Wno-missing-field-initializers -I"$T" -I"$V" "$HERE/prism5_fsr31_test.cpp" -o "$T/test"
"$T/test" "$T"
if command -v spirv-val >/dev/null; then
    for env in vulkan1.1 vulkan1.3; do
        for k in 0 1 2 3 4; do spirv-val --target-env "$env" "$T/p5_$k.spv"; done
        echo "  spirv-val ($env): the 5 unpacked shaders pass"
    done
else
    echo "  spirv-val is not on the PATH: that check did NOT run"
fi
