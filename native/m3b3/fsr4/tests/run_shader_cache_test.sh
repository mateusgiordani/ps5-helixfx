#!/bin/bash
# fsr4/shader_cache.h with the PS5 driver's own cache object, redirected as build-lsfg.sh does. Linux x86-64; needs
# llvm-ar / llvm-objcopy (AR, OBJCOPY) and the driver archives (VK, default driver/prebuilt).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
VK=${VK:-$HERE/../../../../driver/prebuilt}; VK=$(realpath "$VK")
AR=${AR:-llvm-ar}; OBJCOPY=${OBJCOPY:-llvm-objcopy}; CXX=${CXX:-g++}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cd "$T"
"$AR" x "$VK/lib/libps5vk.ps5.a" ps5vk_shader_cache.o
"$OBJCOPY" --redefine-sym getenv=ps5fg_cache_getenv --redefine-sym fopen=ps5fg_log_fopen ps5vk_shader_cache.o
"$CXX" -std=c++20 -O1 -Wall -Wextra -no-pie "$HERE/shader_cache_test.cpp" ps5vk_shader_cache.o \
    "$VK/lib/libpsbc_driver.ps5.a" "$VK/lib/libpsbc_support.ps5.a" -Wl,--gc-sections,-z,noexecstack -o t
./t
