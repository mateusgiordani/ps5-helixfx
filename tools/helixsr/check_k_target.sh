#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/../.."
T=$PWD/artifacts/ps5-build/toolchain
X=$PWD/artifacts/PS5SX2
export LD_LIBRARY_PATH=$T/local/usr/lib/x86_64-linux-gnu
export PS5_CLANG=$T/local/usr/lib/llvm-22/bin/clang PS5_PAYLOAD_SDK=$T/sdk285
mkdir -p artifacts/k-probe
sh "$X/ps5/proto/native/tooling/prospero-clang18" -std=c++20 -O2 -march=znver2 \
    -fno-exceptions -fPIC -DORBIS_VULKAN -I"$X/3rdparty/vulkan/include" \
    -c native/m3b3/fsr4/tests/hxk_target_compile.cpp -o artifacts/k-probe/hxk_target.o
size artifacts/k-probe/hxk_target.o
