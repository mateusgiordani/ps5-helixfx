#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")"
t=$(mktemp -d)
trap 'rm -rf "$t"' EXIT
sed -n '/^static bool f4t_lsfg_block(/,/^    f4q_diet_end(cmd, seq);/p' ../fsr4/fsr4_f4t.inc > "$t/hook.inc"
printf '    return made;\n}\n' >> "$t/hook.inc"
f=../fsr4/fsr4_f4t.inc
sed -n '/^static void f4t_minute(/,/^}/p' $f | sed '1i double f4s_mib(uint64_t v) { return v / 1048576.; }\nuint64_t f4q_kfree() { return 0; }' > "$t/minute.inc"
sed -n '/^static void f4t_building_done(/,/^}/p' $f > "$t/marker.inc"
sed -n '/^    if (!placed)$/,/^}/p' $f > "$t/tail.inc"
# The marker is made before the build and taken away only in the part the test runs.
sed -n '/^static void f4t_build(/,/^    if (!placed)$/p' $f > "$t/head.inc"
grep -q 'mkdir(F4T_BUILDING' "$t/head.inc"
if grep -E 'rmdir|unlink|f4t_building_done' "$t/head.inc"; then echo "crash marker removed before the guard" >&2; exit 1; fi
sed -n '/^static bool fg_render_size_cap(/,/^}/p; /^static bool fg_render_size(/,/^}/p' ../mvfg.inc > "$t/render.inc"
sed -n '/^static bool fg_gen_size(/,/^}/p; /^static bool fg_early_matches(/,/^}/p' ../mvfg.inc > "$t/sequence.inc"
sed -n '/^static void fg_snapshot_pass(/,/^}/p; /^static bool fg_use_early(/,/^}/p; /^static bool es_record(/,/^}/p' ../mvfg.inc > "$t/early.inc"
sed -n '/^struct f4s_bg$/,/^};/p' ../fsr4/fsr4_f4s.inc > "$t/bg.inc"
sed -n '/LSFG uses A\/B\/C after RES/,/^        else if (b.steps)/{ /else if (b.steps)/!p; }' ../fsr4/fsr4_f4s.inc > "$t/harvest.inc"
sed -n '/^static void f4t_bg_line(/,/^}/p' "$f" > "$t/bg_line.inc"
flags=(-std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers
       -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
"${CXX:-c++}" "${flags[@]}" -I"$t" f4w_lsfg_guard_test.cpp -o "$t/check"
"$t/check"
"$t/check" --zero-launch
inc=${VULKAN_INCLUDE:-${HX_PSBC:-$HOME/psbc}/t/third_party/Vulkan-Headers/include}
"${CXX:-c++}" "${flags[@]}" -I"$inc" f4w_guard_shader_test.cpp -l:libvulkan.so.1 -o "$t/shader"
VK_DRIVER_FILES="${VK_DRIVER_FILES:-/usr/share/vulkan/icd.d/lvp_icd.json}" "$t/shader"
