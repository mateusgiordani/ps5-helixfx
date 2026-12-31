# Building HelixFX v1.4.9 / v1.5.0

## License

The combined HelixFX work is **GPL-3.0-only**. See [LICENSE](LICENSE). Keep individual copyright and SPDX notices intact, including upstream GPL-3.0-or-later grants. The combined license reflects GPL-3.0-only components such as `hxk_bundle.h` and `hx_finish.inc`. The PS5 Vulkan driver in `driver/` is GPL-3.0-or-later, Copyright (C) 2026 Mihawk-99.

## Canonical BYOF build

Use a Git checkout because `tools/helixsr/stage_tree.sh` stages files with `git ls-files`. Use Linux or WSL2 with Bash, Git, Python 3, GNU Make, tar, binutils, C and C++17 compilers, LLVM 22, glslangValidator and SPIR-V Tools. The host must permit `unshare -Urm` and a private tmpfs mount at `/tmp`.

The public checkout alone is insufficient. Supply these inputs before running the script from the repository root.

- Set `HX_PSBC` to the PSBC root (default `$HOME/psbc`). Under that root provide `t/third_party/opengnm-psbc/src/amd/vulkan/radv_shader.c` with its matching compiler tree, `t/third_party/Vulkan-Headers/include/` and `t/toolchain/opengnm-psbc-ps5.mak` with its dependencies. The Wave32 stage patches and recompiles the RADV source and replaces an object in a staged copy of the prebuilt archive. The exact external tree revision is unspecified, so independent release reproduction remains unverified.
- Put a PS5SX2 checkout in `artifacts/PS5SX2/`. The script sets `PS5SX2` itself. It uses `ps5/proto/native/tooling/`, `ps5/coreorbis/orbis-shims/ehframe.ld` and `3rdparty/vulkan/include/`.
- Populate `artifacts/ps5-build/toolchain/` with `bin/ps5-native-tool`, `sdk285/` (module SDK and AGC stubs) and `ps5-payload-sdk/` (payload SDK). The script links these into the staged toolchain. It searches `local/usr/lib/llvm-22/bin` and `local/usr/bin` under this directory, then `/usr/lib/llvm-22/bin`, `/usr/bin` and `/bin`. Local shared libraries go in `local/usr/lib/x86_64-linux-gnu`.
- Generate six legacy Wave64 controls in `artifacts/byof-six/model-e-*.hxbin` for the parser checks. Wave32 and NT16 checks also run if packs exist in `artifacts/model-e-default/` and `artifacts/model-e-nt16/`. See the [pack guide](docs/BYOF-GUIDE.md).
- Supply your own `artifacts/ps5-fsr4-control/vicefx-f8.elf` matching the SHA-256 pinned in `tools/helixsr/f8_tables.py`. The build extracts F8 metadata locally. Keep model inputs, generated tables and packs private.

```bash
# Slim (v1.5.0 default, without Trainer/World/Extras):
NODLL=1 SLIM=1 bash tools/helixsr/build_canonical.sh
# Full (v1.4.9 final Full release with Trainer/World/Extras):
NODLL=1 SLIM=0 bash tools/helixsr/build_canonical.sh
```

The payload build sets `NODLL=1` internally. Lossless Scaling uses external packs generated offline. Package the two ELFs after a successful build.

```bash
cd artifacts/external-f8-heap
cp vicefx-external.elf helixfx-external.elf
cp vicefx-external-auto.elf helixfx-external-auto.elf
sha256sum helixfx-external.elf helixfx-external-auto.elf > SHA256SUMS.txt
sha256sum -c SHA256SUMS.txt
```

## Upstream ps5-mvfg reference

The following sections describe the upstream components and legacy build paths. Use the canonical steps above for HelixFX.

## What is in the repo

| Part | Where | Notes |
|---|---|---|
| The payload (launch hook, loader, module) | `native/` | the code this project is about |
| PS5 Vulkan driver — source | `driver/*.c`, `driver/*.h`, `driver/Makefile` | 27 files, GPL-3.0 (Mihawk-99). A Mesa-derived Vulkan driver |
| PS5 Vulkan driver — prebuilt archives | `driver/prebuilt/lib/*.a`, `.../mesa-util/*.o` | ~46 MB; what the module links. Build from `driver/` on firmware 13.00 |
| LSFG frame-gen backend | `third_party/lsfg-vk/` | GPL-3.0, **third-party** (lsfg-vk + Eden Emulator Project), not this project's code |
| FSR 3.1 shaders | `native/m3b3/fsr3/` | MIT, adapted from AMD `FidelityFX-SDK` (`native/m3b3/fsr3/README.md`) |
| VKLoader + VMA | `native/m3b3/vkloader/` | the Vulkan loader shim and AMD VMA (MIT) |
| ps5-native-tool source | `native/tool/` | the module's SCE link step |

The `mesa-util` objects (`u_thread.o`, `anon_file.o`, `os_file.o`) are compiled from **Mesa** (MIT); the driver is
derived from Mesa.

## Legacy build inputs

None of these are ours to redistribute — get them from their own sources and point the build at them:

1. **A PS5 payload SDK + LLVM 22**, for the payload (`native/one/build.sh`). It expects
   `PS5_PAYLOAD_SDK=$HOME/rps5/toolchain/ps5-payload-sdk` and `LLVM_BIN=$HOME/rps5/toolchain/LLVM-22.1.8-Linux-X64/bin`
   (override both).
2. **The module toolchain**, for `native/m3b3/build-m3b3c.sh`: a prospero `clang++`/`ld.lld`/`llvm-objcopy` (the
   scripts default to the `-18` toolchain and `sdk285`; override `CC`, `LLD`, `OBJCOPY`, `PS5_PAYLOAD_SDK`).
3. **Vulkan headers** (Khronos) at `VULKAN_INC` (default `$HOME/build-328/3rdparty/vulkan/include`). VKLoader + VMA
   (AMD, MIT) are in the repo (`native/m3b3/vkloader/`), staged by `native/m3b3/setup.sh`.
4. **Lossless Scaling 3.2.2.0** — your own `Lossless.dll`, for the module's shaders. Put it at the repo root (the
   module build reads `$LOSSLESS_DLL`, default `<repo>/Lossless.dll`). It is a paid app; it is never committed.
   The FSR4 build (`toolchain/fsr4/build-f1-wsl.sh`, `G6_FSR4_F4=1`) needs none and leaves it out of the payload
   (`native/one/build.sh NODLL=1`): its module never reads the DLL.

The **LSFG backend sources** are now in the repo (`third_party/lsfg-vk/`, GPL-3.0, third-party); `setup.sh` uses
them automatically unless you override `LSFG_REF`.

## Legacy build order

```bash
# 0. the SCE link tool (needs clang++ with C++20)
clang++ -O2 -std=c++20 native/tool/*.cpp -lz -o /tmp/g6mod/ps5-native-tool

# 1. the in-game module (links driver/prebuilt by default; set VK to use your own driver build;
#    G6_FSR3=1 is on by default with G6_MVFG=1 — pass G6_FSR3=0 to omit FSR3)
G6_MULTIGEN=1 G6_INLINE=1 G6_MVFG=1 bash native/m3b3/build-m3b3c.sh

# 2. the one-file payload (VARIANT=120 or 60; add TESTER=1 and/or DIAG=1 as needed)
VARIANT=120 bash native/one/build.sh

# base PS5: no 1.25 GiB device-memory pool next to the game (docs/base-ps5-11.40)
SF_POOL_BYTES=0 TESTER=1 VARIANT=120 bash native/one/build.sh
```

### Building without the owner's local paths

`toolchain/` holds a reproducible local setup (tried on Linux with LLVM 23 as the host compiler; the module it builds
has the same layout and import tables as the one built with LLVM 18, and runs on the console):

```bash
bash toolchain/setup.sh                      # downloads the two payload SDKs, makes the AGC link stubs, builds ps5-native-tool
PS5SX2=/path/to/PS5SX2 bash toolchain/build-all.sh   # module + native/one/ps5-fg-tester.elf
```

`PS5SX2` is a checkout of the PS5SX2 repository (its `ps5/proto/native/tooling`, `ehframe.ld` and Vulkan headers are
used). `toolchain/env.sh` exports the same settings for running the individual scripts by hand. Without `~/rps5`,
`native/one/build.sh` uses `toolchain/ps5-payload-sdk` and the host's LLVM by itself.

To build only the loader, without the module toolchain, take the module out of an existing payload:

```bash
MODULE_FROM=/path/to/ps5-fg-tester.elf VARIANT=120 TESTER=1 bash native/one/build.sh
```

The module build (`build-m3b3c.sh` → `setup.sh` → `build-lsfg.sh`) links the driver from `$VK`. By default `$VK` is
the owner's local `~/drv-203/ps5vk-133r57b-dbg` if present, otherwise this repo's `driver/prebuilt`. Set `VK` to
point at a driver you built yourself.

## Rebuilding the driver

`driver/` contains the ps5vk sources. Compiling it into the archives needs its own tree (Mesa build system, the PS5
graphics compiler, SDK bits) which is large and not included; the prebuilt archives in `driver/prebuilt/` are there
for legacy linking. The canonical build still requires the external PSBC inputs above. If you want to rebuild the driver, start from `driver/Makefile` and the
Mesa-derived layout.

## Not included (and why)

- **The SDK / toolchain / Vulkan headers**: third-party or SDK material, not ours to ship.
- **`Lossless.dll`**: a paid app.
- **The full driver build tree** (~11 GB) and frame captures: external inputs. See the canonical requirements above.
