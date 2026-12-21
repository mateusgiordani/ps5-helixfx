#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
# Keep the unmodified driver available for baseline comparisons.
if [ "${HX_LEGACY_DRIVER:-0}" != 1 ]; then
    export HX_DEFAULT=1
    exec bash "$(dirname "$(realpath "$0")")/build_wave32.sh"
fi
cd "$(dirname "$(realpath "$0")")/../.."
A=$(realpath artifacts)
mkdir -p "$A/external-f8-heap"
D=$(mktemp -d)
echo "$D" > "$A/external-f8-heap/builddir"
bash tools/helixsr/stage_tree.sh "$D"
cd "$D"
T=$A/ps5-build/toolchain
for i in bin sdk285 ps5-payload-sdk; do ln -s "$T/$i" toolchain/; done
export PS5SX2="$A/PS5SX2" AR=llvm-ar
export PATH="$T/local/usr/lib/llvm-22/bin:$T/local/usr/bin:/usr/lib/llvm-22/bin:/usr/bin:/bin"
export LD_LIBRARY_PATH="$T/local/usr/lib/x86_64-linux-gnu"
export G6_HELIXSR_BYOF_ONLY=0 G6_F4_EXTERNAL=1
for kernel in f4_exp f4_rcas f4_hist; do
 glslangValidator -V --target-env vulkan1.1 "native/m3b3/fsr4/$kernel.comp" -o "$A/external-f8-heap/$kernel.spv"
 spirv-val --target-env vulkan1.1 "$A/external-f8-heap/$kernel.spv"
done
PYTHONPATH="$A/../tools/helixsr" python3 -B -c 'import sys,pathlib,f8_tables; f8_tables.generate_f8(external=True,comparison=pathlib.Path(sys.argv[1]))' "$A/external-f8-heap"
cp "$A/external-f8-heap/fsr4_f4_data.h" native/m3b3/fsr4/
bash toolchain/fsr4/build-helixsr-byof-wsl.sh
python3 -B "$A/../tools/helixsr/check_hx_region.py" native/one/vicefx-helixsr-byof.elf
cp native/one/vicefx-helixsr-byof.elf "$A/external-f8-heap/helixfx-external.elf"
python3 - "$A/external-f8-heap" <<'PY'
from pathlib import Path
import sys
d=Path(sys.argv[1])
elf=(d/'helixfx-external.elf').read_bytes()
for sig in (b'HXPS5B01', b'HELIXSR E', b'FSR4 external', b'fsr4-f8-lite.f4bin', b'fsr4-f8-full.f4bin'):
    if sig not in elf:
        raise SystemExit('Comparison backend missing')
for kind in ('lite','full'):
    if not (d/f'fsr4-f8-{kind}.f4bin').is_file():
        raise SystemExit('Missing F8 pack')
PY
