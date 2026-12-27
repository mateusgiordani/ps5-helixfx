#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build a clean Bring-Your-Own-File (BYOF) ViceFX + HelixSR Model E PS5 payload.
# Carries ZERO embedded DLSS/HelixSR weights or shaders; loads /data/helixsr/model-e-*.hxbin at runtime.
set -euo pipefail
R="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TC="$R/toolchain"
M3="$R/native/m3b3"
OUT_NAME="${BYOF_OUT:-vicefx-helixsr-byof.elf}"
BYOF_ONLY="${G6_HELIXSR_BYOF_ONLY:-1}"

cd "$R"
if [ -f "$TC/env.sh" ]; then
  # shellcheck disable=SC1091
  . "$TC/env.sh"
fi

export G6_MULTIGEN=1 G6_INLINE=1 G6_MVFG=1 G6_FSR4_F1=0 G6_FSR4_F2=0
export G6_FSR4_F4=1 G6_FSR4_FG="${G6_FSR4_FG:-1}"
export G6_HELIXSR_BYOF=1 G6_HELIXSR_BYOF_ONLY="$BYOF_ONLY"

bash "$M3/setup.sh"
bash "$M3/build-lsfg.sh" > "$TC/module-build-helixsr.log" 2>&1 || { tail -60 "$TC/module-build-helixsr.log"; exit 1; }
if grep -n "error:" "$TC/module-build-helixsr.log"; then
  exit 1
fi
# Prebuilt driver and SDK assertions contain absolute compiler paths. Keep
# basenames at their original offsets, including any suffix-merged strings.
if [ "$G6_HELIXSR_BYOF_ONLY" = 0 ] && [ "${G6_HELIXSR_K_BYOF:-0}" = 1 ]; then
  python3 - /tmp/g6mod/lsfg/mod-native.elf <<'PY'
from pathlib import Path
import re, sys
module = Path(sys.argv[1])
data = module.read_bytes()
root = rb"(?:/home/|/mnt/[a-z]/|/tmp/tmp\.)"
source = root + rb"[ -~]*/(?=[^/\0]+\.(?:c|cpp|h|hpp)\0)"
clean = re.sub(source, lambda m: b" " * len(m[0]), data)
if re.search(root, clean) or len(clean) != len(data):
    sys.exit("unrecognized host path in BYOF module")
module.write_bytes(clean)
PY
fi
cp /tmp/g6mod/lsfg/mod-native.elf "$M3/vk.bin"
(cd "$M3" && "${LLD:-ld.lld}" -m elf_x86_64 -r -b binary -o vk_blob.o vk.bin)
grep -aqF 'HelixSR BYOF' "$M3/vk.bin" || { echo "FAIL: module missing HelixSR BYOF loader"; exit 1; }
echo "module BYOF $(sha256sum "$M3/vk.bin" | cut -c1-8) ($(stat -c %s "$M3/vk.bin") bytes)"

G6_FSR4_F1=0 SF_POOL_BYTES=0 VARIANT=120 NODLL=1 bash native/one/build.sh
mv native/one/ps5-fg.elf "native/one/$OUT_NAME"
echo "$OUT_NAME $(sha256sum "native/one/$OUT_NAME" | cut -c1-8) ($(stat -c %s "native/one/$OUT_NAME") bytes)"
