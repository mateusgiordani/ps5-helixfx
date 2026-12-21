#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build the dedicated PS5 BYOF test ELF with HelixSR Model K (720p->1440p, HXPS5K01)
# alongside Model E (Wave32 + Fast FMA32), FSR4 external, shader cache, and self-mount.
# Outputs strictly to artifacts/model-k-ps5/ without touching artifacts/external-f8-heap/.
set -euo pipefail

here=$(dirname "$(realpath "$0")")
R=$(realpath "$here/../..")
A="$R/artifacts"
O="$A/model-k-ps5"
P="${HX_PSBC:-$HOME/psbc}"
S="$P/t/third_party/opengnm-psbc"
T="$A/ps5-build/toolchain"
HXK_FAST_FMA32="${HXK_FAST_FMA32:-1}"

mkdir -p "$O"

export PATH="$T/local/usr/lib/llvm-22/bin:$T/local/usr/bin:/usr/lib/llvm-22/bin:/usr/bin:/bin"
export LD_LIBRARY_PATH="$T/local/usr/lib/x86_64-linux-gnu"

PACK="$O/model-k-w32-1280x720-2560x1440.hxbin"
if [ ! -f "$PACK" ]; then
    echo "=== packing HXPS5K01 Wave32 720p->1440p (with spirv-val Vulkan 1.3 on all 33 stages) ==="
    python3 -B "$R/tools/helixsr-byof/pack_hxkbin.py" \
        "$A/model-k/frame-720-1440" \
        "$A/model-k/kernels" \
        "$PACK" \
        --wave32 \
        --validator "$T/local/usr/bin/spirv-val"
else
    echo "=== reusing existing $PACK (verifying 33 stages via spirv-val) ==="
    python3 - "$PACK" "$T/local/usr/bin/spirv-val" <<'PYEOF'
import struct, subprocess, sys
from pathlib import Path
b = Path(sys.argv[1]).read_bytes()
val = sys.argv[2]
assert b[:8] == b'HXPS5K01'
for i in range(33):
    off, sz, _ = struct.unpack_from('<III', b, 36 + 12 * (i + 2))
    subprocess.run([val, '--target-env', 'vulkan1.3', '-'], input=b[off:off+sz], check=True)
print('spirv-val Vulkan 1.3 OK: 33/33 stages verified')
PYEOF
fi

if [ "${HXK_PRIVATE:-}" != 1 ]; then
    echo "=== running host ASan+UBSan+-Werror suites ==="
    bash "$R/native/m3b3/fsr4/tests/run_hxk_bundle_test.sh" "$PACK"
    bash "$R/native/m3b3/fsr4/tests/run_hxk_runtime_test.sh" "$PACK"
    reflect_bin=$(mktemp)
    trap 'rm -f "$reflect_bin"' EXIT
    g++ -std=c++17 -Wall -Wextra -Werror -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all \
        "$R/native/m3b3/fsr4/tests/hxk_f4_reflect_test.cpp" -o "$reflect_bin"
    "$reflect_bin" "$PACK"
    rm -f "$reflect_bin"
    bash "$R/tools/helixsr/check_k_target.sh"
    bash "$R/native/one/tests/run_sandbox_mount_test.sh"
    bash "$R/native/one/tests/run_codemem_mode_test.sh"
    exec unshare -Urm bash -c 'mount -t tmpfs tmpfs /tmp && HXK_PRIVATE=1 HXK_FAST_FMA32="$2" bash "$1"' _ "$here/build_model_k.sh" "$HXK_FAST_FMA32"
fi

echo "=== staging isolated build tree in /tmp/tree ==="
cd "$R"
mkdir /tmp/tree
bash tools/helixsr/stage_tree.sh /tmp/tree
cd /tmp/tree

# Apply canonical Model E Wave32 staging + radv_shader.c 0x4832 hook
python3 -B "$here/wave_default.py" /tmp/tree "$S/src/amd/vulkan/radv_shader.c" /tmp/radv_shader.c

for i in bin sdk285 ps5-payload-sdk; do ln -sfn "$T/$i" toolchain/$i; done
export PS5SX2="$A/PS5SX2" AR=llvm-ar PS5_PAYLOAD_SDK="$T/ps5-payload-sdk"
export G6_HELIXSR_BYOF_ONLY=0 G6_F4_EXTERNAL=1 G6_HELIXSR_K_BYOF=1 VK=/tmp/tree/driver/prebuilt
export F4_CACHE_PROFILE="model-k-w32-fma${HXK_FAST_FMA32}"

if [ "$HXK_FAST_FMA32" = 1 ]; then
    [ "$(grep -Fc '== 0x4832u) {' /tmp/radv_shader.c)" = 1 ]
    sed -i '/== 0x4832u) {/a\         ((struct ac_compiler_info *)compiler_info->ac)->has_fast_fma32 = true;' /tmp/radv_shader.c
fi

cat >/tmp/wave.mk <<'EOF'
include ../../toolchain/opengnm-psbc-ps5.mak
test:
	$(CC) $(CFLAGS) -g0 -ffunction-sections -fdata-sections -c /tmp/radv_shader.c -o /tmp/radv_shader.ps5.o
EOF
make -s -C "$S" -f /tmp/wave.mk
lib=$VK/lib/libpsbc_driver.ps5.a
llvm-ar p "$lib" radv_shader.ps5.o > /tmp/stock.o
llvm-objcopy --redefine-sym vk_debug_report=psbc_vk_debug_report --redefine-sym vk_spec_info_to_nir_spirv=psbc_vk_spec_info_to_nir_spirv /tmp/radv_shader.ps5.o
diff <(nm -g /tmp/stock.o | awk '{print $NF}' | sort) <(nm -g /tmp/radv_shader.ps5.o | awk '{print $NF}' | sort)
llvm-ar r "$lib" /tmp/radv_shader.ps5.o
llvm-ar p "$lib" radv_shader.ps5.o | cmp - /tmp/radv_shader.ps5.o

for k in f4_exp f4_rcas f4_hist; do
    glslangValidator -V --target-env vulkan1.1 native/m3b3/fsr4/$k.comp -o "$O/$k.spv"
done
PYTHONPATH="$here" python3 -B -c 'import sys,pathlib,f8_tables; f8_tables.generate_f8(external=True,comparison=pathlib.Path(sys.argv[1]))' "$O"
cp "$O/fsr4_f4_data.h" native/m3b3/fsr4/

r=0
BYOF_OUT=vicefx-model-k.elf bash toolchain/fsr4/build-helixsr-byof-wsl.sh || r=$?
cp toolchain/module-build-helixsr.log "$O/module-build-model-k.log" || true
[ "$r" = 0 ] || exit "$r"

elf=native/one/vicefx-model-k.elf
python3 -B "$here/check_hx_region.py" "$elf"
for sig in \
    'sandbox mount:' 'sandbox-mount.txt' 'ps5-fg-no-selfmount' 'nullfs' \
    'HX W32 verified phase' 'model-e-w32-' 'HXPS5B01' 'HELIXSR E' \
    'HXK W32 verified phase' 'model-k-w32-' 'HXPS5K01' 'HELIXSR K' 'upscaler-helixsr-k' 'PS5VK_MAX_EXTENT_2D' \
    'FSR4 external' 'fsr4-f8-lite.f4bin' 'fsr4-f8-full.f4bin'; do
    grep -aqF "$sig" "$elf" || { echo "FAIL: missing signature $sig in $elf" >&2; exit 1; }
done
if grep -aqF 'Lossless.dll.bin' "$elf"; then
    echo "FAIL: unexpected embedded Lossless.dll in BYOF ELF" >&2
    exit 1
fi
cp "$elf" "$O/vicefx-model-k.elf"
cp /tmp/g6mod/lsfg/mod-native.elf "$O/mod-native.elf"
echo "=== DONE ==="
sha256sum "$O/vicefx-model-k.elf" "$PACK"
