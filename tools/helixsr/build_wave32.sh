#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
here=$(dirname "$(realpath "$0")")
A=$(realpath "$here/../../artifacts")
width=32
if [ "${HX_SPLIT:-0}" = 1 ]; then width=split; fi
if [ "${HX_CONTROL64:-0}" = 1 ]; then width=64; fi
if [ "${HX_AB:-0}" = 1 ]; then [ "$width" = 32 ]; width=ab; fi
if [ "${HX_DEFAULT:-0}" = 1 ]; then [ "$width" = 32 ]; width=default; fi
# Default production profile (including its timing probe). Keep historical
# wave experiments unchanged unless explicitly requested.
if [ "$width" = default ]; then : "${HX_FAST_FMA32:=1}"; fi
case "${HX_FAST_FMA32:-0}:$width" in
    0:*|1:default|1:32) ;;
    *) echo "Invalid HX_FAST_FMA32 or incompatible wave profile" >&2; exit 2 ;;
esac
case "${HX_SIMD_AB:-0}" in
    0) ;;
    1) [ "$width:${HX_WAVE_COST:-0}:${HX_FAST_FMA32:-0}" = default:1:1 ] || exit 2 ;;
    *) exit 2 ;;
esac
O=$A/wave$width-ps5
if [ "$width" = default ]; then O=$A/external-f8-heap; fi
if [ "${HX_WAVE_COST:-0}" = 1 ]; then
    [ "$width" = default ]
    O=$A/wave32-cost-passes
    if [ "${HX_FAST_FMA32:-0}" = 1 ]; then O=$A/wave32-fast-fma32; mkdir -p "$O"; fi
fi
if [ "$width" = default ] && [ "$HX_FAST_FMA32" = 0 ] && [ "${HX_WAVE_COST:-0}" = 0 ]; then
    O=$A/wave32-control-no-fma
fi
if [ "${HX_SIMD_AB:-0}" = 1 ]; then O=$A/wave32-simd-ab; fi
case "${HX_OUTPUT_MIX:-0}" in
    0) ;;
    1|fp16|lds) [ "$width:${HX_WAVE_COST:-0}:${HX_FAST_FMA32:-0}:${HX_SIMD_AB:-0}" = default:1:1:0 ] || exit 2
       case "$HX_OUTPUT_MIX" in
           1) profile=mix152; units="radv_postprocess_nir_standalone nir_range_analysis" ;;
           fp16) profile=fp16-152; units=radv_postprocess_nir_standalone ;;
           lds) profile=lds152; units=nir_range_analysis ;;
       esac
       O=$A/wave32-$profile ;;
    *) exit 2 ;;
esac
case "${F4_NT:-0}:${F4_NT_CONTROL:-0}" in
    0:0) ;;
    1:0|0:1)
        [ "$width:${HX_OUTPUT_MIX:-0}:${HX_SIMD_AB:-0}:$HX_FAST_FMA32" = default:0:0:1 ] || exit 2
        case "${F4_NT_BINDINGS:=33,34,38}" in 38|38,34|33,34,38) ;; *) exit 2;; esac
        case "${F4_NT_RCAS:=1}" in 0|1) ;; *) exit 2;; esac
        export F4_NT_BINDINGS F4_NT_RCAS
        O="$A/f4-nt-test/post${F4_NT:-0}-$F4_NT_BINDINGS-rcas$F4_NT_RCAS-cost${HX_WAVE_COST:-0}"
        ;;
    *) exit 2;;
esac
case "${HX_DRIVER_DIAG:-off}" in
    off) ;;
    base|tiles|extent|both)
        [ "$width:${HX_WAVE_COST:-0}:${F4_NT:-0}:${F4_NT_CONTROL:-0}:${HX_OUTPUT_MIX:-0}:${HX_SIMD_AB:-0}:$HX_FAST_FMA32" = default:1:0:0:0:0:1 ] || exit 2
        O="$A/driver-diag/$HX_DRIVER_DIAG"
        ;;
    *) exit 2 ;;
esac
if [ "${HX_GRAPHICS_ONLY:-0}" = 1 ]; then
    case "$O" in "$A"/driver-diag/*|"$A"/f4-nt-test/*) ;; *) exit 2;; esac
fi
unset F4_CACHE_PROFILE
mkdir -p "$O"
P=${HX_PSBC:-$HOME/psbc}
S=$P/t/third_party/opengnm-psbc
[ "${HXW_PRIVATE:-}" = 1 ] || exec unshare -Urm bash -c 'mount -t tmpfs tmpfs /tmp && HXW_PRIVATE=1 bash "$1"' _ "$here/build_wave32.sh"
if [ "$width" = 64 ]; then
    mkdir -p "$O/packer"
    cp "$here"/../../tools/helixsr-byof/{compact,pack_hxbin}.py "$O/packer/"
    cp "$A/byof-six/model-e-1280x720-2560x1440.hxbin" "$O/model-e-w64-1280x720-2560x1440.hxbin"
fi
if [ "$width" = default ] || [ "$width" = ab ]; then mkdir -p "$O"; elif [ "$width" = split ]; then python3 -B "$here/wave_split.py"; else python3 -B "$here/stage_wave32.py" tag "$O/model-e-w$width-1280x720-2560x1440.hxbin"; fi
cd "$here/../.."
mkdir /tmp/tree
bash tools/helixsr/stage_tree.sh /tmp/tree
cd /tmp/tree
if [ "${HX_DRIVER_DIAG:-off}" != off ]; then python3 -B "$here/stage_driver_diag.py" /tmp/tree "$HX_DRIVER_DIAG"; fi
if [ "$width" = default ] || [ "$width" = ab ]; then python3 -B "$here/wave_${width}.py" /tmp/tree "$S/src/amd/vulkan/radv_shader.c" /tmp/radv_shader.c; elif [ "$width" = split ]; then python3 -B "$here/wave_split.py" /tmp/tree "$S/src/amd/vulkan/radv_shader.c" /tmp/radv_shader.c; else python3 -B "$here/stage_wave32.py" stage /tmp/tree "$S/src/amd/vulkan/radv_shader.c" /tmp/radv_shader.c; fi
if [ "${HX_WAVE_COST:-0}" = 1 ]; then python3 -B "$here/stage_cost.py"; fi
if [ "${HX_SIMD_AB:-0}" = 1 ]; then python3 -B "$here/stage_simd.py"; fi
T=$A/ps5-build/toolchain
for i in bin sdk285 ps5-payload-sdk; do ln -sfn "$T/$i" toolchain/$i; done
export PS5SX2="$A/PS5SX2" AR=llvm-ar PS5_PAYLOAD_SDK="$T/ps5-payload-sdk"
export PATH="$T/local/usr/lib/llvm-22/bin:$T/local/usr/bin:/usr/lib/llvm-22/bin:/usr/bin:/bin"
export LD_LIBRARY_PATH="$T/local/usr/lib/x86_64-linux-gnu"
export G6_HELIXSR_BYOF_ONLY=0 G6_F4_EXTERNAL=1 VK=/tmp/tree/driver/prebuilt
if [ "${G6_HELIXSR_K_BYOF:-0}" = 1 ]; then
    [ "$width" = default ] || exit 2
    export F4_CACHE_PROFILE="unified-ek-w32-fma$HX_FAST_FMA32"
# libps5vk is prebuilt. Compile its format table from this checkout and verify
# that enabling R16F storage is the only change to the staged driver's ABI.
(
    archive="$VK/lib/libps5vk.ps5.a"
    llvm-ar p "$archive" ps5vk_image.o > /tmp/ps5vk_image.o
    llvm-objcopy --dump-section .rodata.ps5vk_formats=/tmp/old-formats /tmp/ps5vk_image.o
    {
        echo '#include <stdbool.h>'
        echo '#include <stdio.h>'
        echo '#include <vulkan/vulkan_core.h>'
        tr -d '\r' < driver/ps5vk_private.h | sed -n '/^#define PS5VK_FORMAT_SWIZZLE_/p; /^struct ps5vk_format {$/,/^};/p'
        tr -d '\r' < driver/ps5vk_image.c | sed -n '/^static const struct ps5vk_format ps5vk_formats\[\] = {$/,/^};/p'
        cat <<'C'
int main(void) {
    struct ps5vk_format old[sizeof(ps5vk_formats)/sizeof(*ps5vk_formats)];
    if (fread(old, sizeof(old), 1, stdin) != 1 || getchar() != EOF) return 1;
    unsigned matches = 0;
    for (unsigned i = 0; i < sizeof(old)/sizeof(*old); ++i)
        if (old[i].format == VK_FORMAT_R16_SFLOAT) {
            old[i].optimal_features |= VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
            ++matches;
        }
    if (matches != 1 || __builtin_memcmp(old, ps5vk_formats, sizeof(old))) return 2;
    return fwrite(ps5vk_formats, sizeof(old), 1, stdout) != 1;
}
C
    } > /tmp/hx_formats.c
    cc -I"$P/t/third_party/Vulkan-Headers/include" /tmp/hx_formats.c -o /tmp/hx_formats
    /tmp/hx_formats < /tmp/old-formats > /tmp/new-formats
    llvm-objcopy --update-section .rodata.ps5vk_formats=/tmp/new-formats /tmp/ps5vk_image.o
    llvm-ar r "$archive" /tmp/ps5vk_image.o
    llvm-ar p "$archive" ps5vk_image.o | cmp - /tmp/ps5vk_image.o
    echo "ps5vk: verified R16F storage in staged format table"
)
fi
if [ "${HX_FAST_FMA32:-0}" = 1 ]; then
    # PSBC allocates mutable ac_info in per-compile scratch. Only opt in
    # inside the HelixSR Wave32 marker branch, keeping the stock PSBC object.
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
if [ "${HX_OUTPUT_MIX:-0}" != 0 ]; then
    python3 -B "$here/stage_output_mix.py" stage
    cat >/tmp/mix.mk <<'EOF'
include ../../toolchain/opengnm-psbc-ps5.mak
mix:
	$(CC) $(CFLAGS) -Isrc/amd/vulkan -g0 -ffunction-sections -fdata-sections -c /tmp/radv_postprocess_nir_standalone.c -o /tmp/radv_postprocess_nir_standalone.ps5.o
	$(CC) $(CFLAGS) -Isrc/compiler/nir -g0 -ffunction-sections -fdata-sections -c /tmp/nir_range_analysis.c -o /tmp/nir_range_analysis.ps5.o
EOF
    make -s -C "$S" -f /tmp/mix.mk mix
    for unit in $units; do
        obj=$unit.ps5.o
        llvm-ar p "$lib" "$obj" >/tmp/old.o
        test -s /tmp/old.o
        diff <(nm -g --defined-only /tmp/old.o | awk '{print $NF}' | sort) <(nm -g --defined-only /tmp/"$obj" | awk '{print $NF}' | sort)
        llvm-ar r "$lib" /tmp/"$obj"
        llvm-ar p "$lib" "$obj" | cmp - /tmp/"$obj"
        cp /tmp/"$obj" "$O/"
    done
fi
cp /tmp/radv_shader.c /tmp/radv_shader.ps5.o native/m3b3/fsr4/hx_bundle.h "$O/"
if [ "$width" = default ]; then
    g++ -std=c++17 -I"$O" "$here/wave_default_test.cpp" -o /tmp/default-test
    /tmp/default-test "$A"/byof-six/model-e-*.hxbin
    if compgen -G "$A/model-e-default/model-e-w32-*.hxbin" >/dev/null; then
        /tmp/default-test "$A"/model-e-default/model-e-w32-*.hxbin
    fi
    if compgen -G "$A/model-e-nt16/model-e-w32-*.hxbin" >/dev/null; then
        /tmp/default-test "$A"/model-e-nt16/model-e-w32-*.hxbin
    fi
elif [ "$width" = ab ]; then
    g++ -std=c++17 -I"$O" /tmp/wave_guard_test.cpp -o /tmp/wave-guard-test
    /tmp/wave-guard-test "$A"/wave32-ps5/model-e-w32-*.hxbin "$A"/wave64-ps5/model-e-w64-*.hxbin "$A"/wavesplit-ps5/model-e-wsplit-*.hxbin
else
for spv in "$O"/pipe*.spv; do spirv-val --target-env vulkan1.3 "$spv"; done
[ "$width" = split ] || cp "$here"/wave_guard{.h,_test.cpp} /tmp/
reject="$A/byof-six/model-e-1280x720-2560x1440.hxbin"
if [ "$width" = 64 ]; then
    sed -i 's/!(body/(body/' /tmp/wave_guard.h
    sed -i 's/0x4832/0x4864/g;s/0x8041/0x0041/g;s/Wave32/Wave64/g' /tmp/wave_guard_test.cpp
    reject="$A/wave32-ps5/model-e-w32-1280x720-2560x1440.hxbin"
fi
g++ -std=c++17 -I"$O" /tmp/wave_guard_test.cpp -o /tmp/wave-guard-test
/tmp/wave-guard-test "$O/model-e-w$width-1280x720-2560x1440.hxbin" "$reject"
fi
for k in f4_exp f4_rcas f4_hist; do glslangValidator -V --target-env vulkan1.1 native/m3b3/fsr4/$k.comp -o "$O/$k.spv"; done
if [ "${F4_NT:-0}" = 1 ] || [ "${F4_NT_CONTROL:-0}" = 1 ]; then
    if [ "${F4_NT:-0}:${F4_NT_RCAS}" = 1:1 ]; then
        glslangValidator -V --target-env vulkan1.3 native/m3b3/fsr4/f4_rcas.comp -o "$O/rcas-control.spv"
        python3 -B "$here/patch_f4_nt.py" --rcas "$O/rcas-control.spv" "$O/f4_rcas.spv"
        spirv-val --target-env vulkan1.3 "$O/f4_rcas.spv"
    fi
    export F4_CACHE_PROFILE="f4-nt-v1-${F4_NT:-0}-$F4_NT_BINDINGS-$F4_NT_RCAS"
fi
PYTHONPATH="$here" python3 -B -c 'import sys,pathlib,f8_tables; f8_tables.generate_f8(external=True,comparison=pathlib.Path(sys.argv[1]))' "$O"
cp "$O/fsr4_f4_data.h" native/m3b3/fsr4/
if [ "${HX_GRAPHICS_ONLY:-0}" = 1 ]; then
    # End at the linked graphics module, before packaging or starting a game.
    sed '/^cp \/tmp\/g6mod\/lsfg\/mod-native.elf /,$d' toolchain/fsr4/build-helixsr-byof-wsl.sh > toolchain/fsr4/graphics-only.sh
    grep -q 'build-lsfg.sh' toolchain/fsr4/graphics-only.sh
    if grep -q "native/one/build.sh" toolchain/fsr4/graphics-only.sh; then exit 2; fi
    bash toolchain/fsr4/graphics-only.sh
    cp /tmp/g6mod/lsfg/mod-native.elf toolchain/module-build-helixsr.log "$O/"
    python3 -B "$here/check_hx_region.py" "$O/mod-native.elf"
    exit 0
fi
r=0; bash toolchain/fsr4/build-helixsr-byof-wsl.sh || r=$?
cp toolchain/module-build-helixsr.log "$O/" || true
[ $r = 0 ] || exit $r
elf=native/one/vicefx-helixsr-byof.elf
python3 -B "$here/check_hx_region.py" "$elf"
if [ "$width" = default ]; then
    for sig in 'sandbox mount:' 'sandbox-mount.txt' 'ps5-fg-no-selfmount' 'nullfs' 'HX W32 verified phase' 'model-e-w32-' 'HXPS5B01' 'HELIXSR E' 'FSR4 external' 'fsr4-f8-lite.f4bin' 'fsr4-f8-full.f4bin'; do grep -aqF "$sig" "$elf"; done
    [ -s "$O/fsr4-f8-lite.f4bin" ] && [ -s "$O/fsr4-f8-full.f4bin" ] || exit 1
    if [ "${HX_WAVE_COST:-0}" = 1 ]; then
        grep -aqF 'HXC stages build' "$elf"
        grep -aqF '/data/ps5-fg-cost' "$elf"
        if [ "${HX_OUTPUT_MIX:-0}" != 0 ]; then
            tag=$(sed -n 's/.*shader cache: .*tag \([0-9a-f]*\)$/\1/p' "$O/module-build-helixsr.log")
            [ "${#tag}" = 16 ] && [ "$tag" != 31cf347413cffce6 ] || exit 1
            echo "$profile cache $tag"
            cp "$elf" "$O/vicefx-${profile}-cost.elf"
            sha256sum "$O/vicefx-${profile}-cost.elf"
            exit 0
        fi
        if [ "${HX_SIMD_AB:-0}" = 1 ]; then grep -aqF 'SIMD5=%u' "$elf"; fi
        cp "$elf" "$O/vicefx-wave32-cost.elf"
        sha256sum "$O/vicefx-wave32-cost.elf"
        exit 0
    fi
    if [ "${G6_HELIXSR_K_BYOF:-0}" = 1 ]; then
        module=/tmp/g6mod/lsfg/mod-native.elf
        python3 -B "$here/check_hx_region.py" "$module"
        python3 - "$module" <<'PY'
from pathlib import Path
import sys
table = Path("/tmp/new-formats").read_bytes()
if not table or table not in Path(sys.argv[1]).read_bytes():
    sys.exit("R16F storage table missing from linked module")
print("ps5vk: verified R16F storage in linked module")
PY
        for sig in 'HXK W32 verified phase' 'model-k-w32-' 'HXPS5K01' 'HELIXSR K' 'upscaler-helixsr-k' 'PS5VK_MAX_EXTENT_2D'; do
            grep -aqF "$sig" "$module" || { echo "Missing Model K signature $sig" >&2; exit 1; }
        done
        if [ "${G6_FSR4_LSFG:-0}" = 1 ]; then
            grep -aqF 'F4t (LSFG beside FSR4)' "$module" || { echo "Missing LSFG support" >&2; exit 1; }
        fi
        if grep -aqF 'Lossless.dll.bin' "$elf"; then exit 1; fi
        cp "$module" "$O/mod-native.elf"
        sha256sum "$O/mod-native.elf"
    fi
    cp "$elf" "$O/vicefx-external.elf"
    PAYLOAD="$(realpath "$elf")" OUT=vicefx-external-auto.elf bash native/auto/build.sh
    grep -aqF 'cleaned up orphan mount' native/auto/vicefx-external-auto.elf
    cp native/auto/vicefx-external-auto.elf "$O/vicefx-external-auto.elf"
    sha256sum "$O/vicefx-external.elf" "$O/vicefx-external-auto.elf"
    # v1.4.9: the top-level ELFs are the latest build (unchanged layout). Each variant also keeps its own copy, so a
    # slim (G6_EXTRAS=0) and a full (G6_EXTRAS=1) build never overwrite each other; BUILD-VARIANT names the latest.
    variant=full; if [ "${G6_EXTRAS:-1}" = 0 ]; then variant=slim; fi
    mkdir -p "$O/$variant"
    for f in mod-native.elf vicefx-external.elf vicefx-external-auto.elf; do
        if [ -f "$O/$f" ]; then cp "$O/$f" "$O/$variant/$f"; fi
    done
    printf '%s G6_EXTRAS=%s\n' "$variant" "${G6_EXTRAS:-1}" > "$O/BUILD-VARIANT.txt"
    echo "build variant: $variant (also in $O/$variant/)"
    exit 0
elif [ "$width" = ab ]; then grep -aqF "HX AB verified phase" "$elf"; grep -aqF "HelixSR wave" "$elf"; elif [ "$width" = split ]; then grep -aqF "HX SPLIT verified phase" "$elf"; else grep -aqF "HX W$width verified phase" "$elf"; fi
[ "$width" = ab ] || grep -aqF "model-e-w$width-" "$elf"
cp "$elf" "$O/vicefx-wave$width.elf"
cp /tmp/g6mod/lsfg/llvm-pie.elf "$O/"
sha256sum "$O/vicefx-wave$width.elf"
