# BYOF Guide — Bring Your Own File (`ps5-helixfx`)

## HelixFX v1.4.8 pack selection

For **HELIXSR E FAST**, install the existing Wave32 NT16 Model E pack that outputs **2560x1440**, even for 4K. Match the input to your render size (720p, 1080p or 1440p). For example, 1080p to 4K uses `/data/helixsr/model-e-w32-1920x1080-2560x1440.hxbin`. At 1440p output, FAST skips the finish. Direct HELIXSR E still uses the pack matching the final output.

At 4K, E FAST defaults to Catmull-Rom and K Hybrid defaults to Lanczos2-AR. Select EASU explicitly to keep the old K Hybrid look. Optional LS1 uses your own `/data/ps5-lsfg/ls1.pack` and adds 42.2 MiB. If LS1 is unavailable, FAST falls back to Catmull-Rom and K Hybrid to EASU. Generate packs locally on your PC and transfer only the packs.

`ps5-helixfx` enforces a **strict Bring Your Own File (BYOF)** architecture. Neither this repository nor the compiled PS5 payload ELF (`helixfx-external.elf`, built with `NODLL=1`) embeds any proprietary DLSS/HelixSR neural weights, SPIR-V kernels, FSR4 model weights, or third-party DLLs.

Instead, the PS5 payload provides the open-source Vulkan compute runtime, chunked streaming loader (`f4_stream.h`), on-disk shader cache (`shader_cache.h`), and automatic sandbox `nullfs` self-mount (`sandbox_mount.inc`). At launch, it discovers and loads only the model packs you generate locally from your own files — using either the standalone **[ps5-helixfx-packer](https://github.com/mateusgiordani/ps5-helixfx-packer)** repository or the in-tree scripts under `tools/helixsr-byof/` and `tools/helixsr/` — and place in `/data/helixsr/` (and optionally `/data/ps5-lsfg/`).

> **Important:** Never redistribute `.hxbin`, `.f4bin`, `helixsr.dll`, NVIDIA DLSS DLLs, or Lossless Scaling DLL. Checksums in the pack headers (`FNV-64` / `FNV-32`) detect transfer corruption; they do not authenticate third-party GPU code — use only packs generated on your own machine from trusted local inputs.

---

## 1. Canonical PS5 Directory Layout

The payload automatically creates these directories on `/data` (mode `0777`) and mounts `/data` into the game's sandbox (`/mnt/sandbox/<TITLE_ID>_<SUFFIX>/data`) via `nullfs` — **no ShadowMount+ required**.

| PS5 Path | Model / Feature | Format | Notes |
|---|---|---|---|
| `/data/helixsr/model-e-w32-1280x720-2560x1440.hxbin` | **HelixSR E** (`720p → 1440p`) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated (`~2.05–2.09 ms` GPU, `142.5 MiB` VRAM, 16 kernels) |
| `/data/helixsr/model-e-w32-1920x1080-2560x1440.hxbin` | **HelixSR E** (`1080p → 1440p`) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated |
| `/data/helixsr/model-e-w32-2560x1440-2560x1440.hxbin` | **HelixSR E** (`1440p → 1440p` Native AA) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated (20 split-K pipelines, `177.5 MiB` VRAM) |
| `/data/helixsr/model-e-w32-1280x720-3840x2160.hxbin` | **HelixSR E** (`720p → 4K`) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated |
| `/data/helixsr/model-e-w32-1920x1080-3840x2160.hxbin` | **HelixSR E** (`1080p → 4K`) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated |
| `/data/helixsr/model-e-w32-2560x1440-3840x2160.hxbin` | **HelixSR E** (`1440p → 4K`) | `HXPS5B01` (Wave32 + NT16) | Hardware-validated |
| `/data/helixsr/model-k-w32-1280x720-2560x1440.hxbin` | **HelixSR K** (`720p → 1440p`) | `HXPS5K01` (Wave32) | Hardware-validated (`263.7 MiB` VRAM inside `320 MiB` pool; `~5.10–5.28 ms` FG OFF; **`~4.72–4.80 ms` + `MOTION x2` FG ON locking `30 → 60 fps`**) |
| `/data/helixsr/model-k-w32-1920x1080-2560x1440.hxbin` | **HelixSR K / K Hybrid** (`1920x1080 → 2560x1440`) | `HXPS5K01` (Wave32) | Registered pair. For 1080p K Hybrid at 4K, use this 1440p intermediate and a spatial finish. |
| `/data/helixsr/model-k-w32-1280x720-3840x2160.hxbin` | **HelixSR K** (`720p → 4K`) | `HXPS5K01` (Wave32) | Host-validated (`410 MiB` isolated pool since v1.4.1); experimental 4K launch (FG OFF + *Keep after restart* ON) |
| `/data/helixsr/fsr4-f8-lite.f4bin` | **FSR4-SOLIZ LITE** (external F8) | `F4PS5B01` | Streamed on demand; size and FNV-64 matched against the compiled ELF |
| `/data/helixsr/fsr4-f8-full.f4bin` | **FSR 4.1.2 Full** (external F8) | `F4PS5B01` | Streamed on demand (`~4.0–4.5 ms` GPU at `720p → 1440p`, `149.7 MiB` VRAM) |
| `/data/ps5-lsfg/lsfg.pack` | **LSFG 3.1** frame generator (optional) | `HXLSFG01` ABI v1 (`pack_lsfg.py`) | Built offline from your own Steam LS 3.1/3.2 Lossless Scaling DLL (`1.68–1.74 ms` GPU on Base PS5, `40 MiB` pool, `76/76` disk-cached) |
| `/data/ps5-lsfg/lsfg4.pack` | **LSFG 4.0** frame generator (optional) | `HXLSFG01` ABI v2 (`pack_lsfg4.py`) | Built offline from your own Steam LS 3.3.0.0 Lossless Scaling DLL (`8.1 MiB` aliased network at `4K 25%`, separate `LSFG 4.0` menu entry) |
| `/data/ps5-lsfg/ls1.pack` | **LS1 Performance** finish for `HELIXSR E FAST` or `HELIXSR K HYBRID` (optional) | `HXLS1001` (`pack_ls1.py`) | Built offline from your own Steam Lossless Scaling DLL (`+0.22 ms` over EASU on Base PS5, `+3.45 dB` PSNR-Y; opt-in `/data/ps5-fg-hxk-ls1`) |

**Filename fallback & partial installs:**
- You only need to install the files for the upscalers and resolution pairs you actually want to use. At startup, ViceFX reads only the small headers of present bundles and reserves VRAM solely for eligible installed profiles; any unmatched pair safely falls back to `GAME TAA`.
- For Model E, the canonical Wave32 runtime checks `model-e-w32-<in>-<out>.hxbin` (and falls back to `model-e-<in>-<out>.hxbin` for legacy Wave64 builds). For Model K, the runtime checks `model-k-w32-<in>-<out>.hxbin` and falls back to `model-k-<in>-<out>.hxbin`.
- Renaming one resolution bundle to another resolution filename will be rejected by the header/layout signature verifier.

---

## 2. Generating HelixSR Model E Packs (`.hxbin`, Wave32 + NT16)

Model E packs are built on Windows from your own locally compiled **HelixSR 3.4.1 `--vulkan`** `helixsr.dll` (built from your own NVIDIA DLSS 310.7.0 DLL following the upstream [HelixSR](https://github.com/lonewolf0622/HelixSR) setup instructions).

### Prerequisites (Windows + WSL)

Run the Model E steps from the root of the standalone **ps5-helixfx-packer** checkout. Use the version whose `include/hx_bundle.h` accepts both legacy Wave64 (flags 3) and Wave32/NT16 (flags 6). The verifier compiles against this bundled header without a staged runtime build. Keep all generated files private.

- Windows requires Python 3.10+, 64-bit MinGW-w64 `g++` and its runtime DLLs on PATH, Vulkan headers and runtime, public NGX headers and your own Vulkan-enabled HelixSR DLL.
- WSL/Linux requires Python 3.10+, C++17 `g++` and `spirv-val` from SPIR-V Tools on PATH.

### Step 1 — Compile the capture helper

Adjust the three input paths in PowerShell.

```powershell
$vk  = 'C:\SDK\Vulkan\Include'
$ngx = 'C:\SDK\NGX\include'
$dll = 'C:\SDK\HelixSR\helixsr.dll'
New-Item -ItemType Directory -Force out | Out-Null
g++ -std=c++17 -O2 -I include -I $vk -I $ngx model_e/reference.cpp "$env:SystemRoot\System32\vulkan-1.dll" -o out/capture.exe
```

### Step 2 — Generate six controls and both Wave32 variants

```powershell
python -B model_e/from_dll.py $dll --capture-exe out/capture.exe --profile all -o out/byof-six
python -B model_e/pack_wave32.py --dll $dll --capture-exe out/capture.exe --profile all -o out/model-e-default
python -B model_e/pack_wave32.py --nt16 --profile all --src-dir out/model-e-default --nt16-dir out/model-e-nt16
```

### Step 3 — Verify every generated Model E pack

The Python verifier checks the profile and every pipeline's generator word. Only Wave32 and NT16 use `0x4832`.

```powershell
$env:HELIXFX_W32_DIR = "out/model-e-default"
python -B model_e/test_nt16_all.py
Get-ChildItem out/byof-six,out/model-e-default,out/model-e-nt16 -Filter *.hxbin | ForEach-Object {
    python -B model_e/pack_hxbin.py --verify $_.FullName
    if ($LASTEXITCODE) { throw "Verification failed for $_" }
}
```

Run the C++ parser and SPIR-V validation from the same checkout in WSL.

```bash
python3 -B model_e/verify_wave_default.py --legacy-dir out/byof-six --w32-dir out/model-e-default --nt16-dir out/model-e-nt16 --validator spirv-val
```

For the full reference set, expect exit code zero and `Validated SPIR-V modules: 208 (NT16 bundles: 6/6)`. The C++ parser checks all three profiles. The module count covers the Wave32 and NT16 sets. For a runtime build, copy the three output directories into the runtime checkout's `artifacts/` directory.

---

## 3. Generating HelixSR Model K Packs (`HXPS5K01`, Wave32)

Model K packs (`HXPS5K01`) bundle the 33-stage Preset K Vulkan network, exposure/reduction auxiliary stages, constant templates, and arena tables from your own local `k_frame_prep` recording and extracted Preset K SPIR-V kernels.

### Prerequisites
- Local recordings under `<recordings-dir>/frame-<in_h>-<out_h>/` (each containing `frames.bin`, `arena.bin`, `ktable.h`, and the 5 auxiliary shaders `expo_sum.spv`, `dump_reduce.spv`, `dump_expo.spv`, `dump_input.spv`, `dump_keep.spv`).
- Extracted Preset K network SPIR-V shaders (`SPV_*.spv`) in `<kernels-dir>`.
- `spirv-val` for Vulkan 1.3 validation.

For 1080p K Hybrid, supply `frame-1080-1440/` even when the final display resolution is 4K.

### Pack and validate Model K (WSL / Linux)

Return to the HelixFX runtime checkout for these commands.

```bash
export LD_LIBRARY_PATH="$PWD/artifacts/ps5-build/toolchain/local/usr/lib/x86_64-linux-gnu"

python3 -B tools/helixsr-byof/pack_hxkbin.py \
  artifacts/model-k \
  artifacts/model-k/kernels \
  artifacts/model-k-ps5 \
  --all --wave32 \
  --validator artifacts/ps5-build/toolchain/local/usr/bin/spirv-val
```

- `--ro-weights` (optional, **needs HelixFX 1.4.1 or newer**) moves the static weight reads of eight kernels to a read-only binding. It measured 5.58% less GPU time on BC-250 (720p to 4K) with identical output; PS5 is not measured yet. Older modules refuse such a pack and stay on GAME TAA, so keep the plain pack if you switch between versions. HelixFX 1.4.1 accepts both.
- `--all` scans `frame-{720,1080,1440}-{1440,2160}` and packs every pair whose layout, constants, and table signatures match the verified pins in `pack_hxkbin.py` and `native/m3b3/fsr4/hxk_bundle.h`.
- Each generated file is validated stage-by-stage with `spirv-val --target-env vulkan1.3`.
- Optional host verification (ASan/UBSan C++ parser + runtime reflection + optional GPU CRC replay):

```bash
bash native/m3b3/fsr4/tests/run_hxk_bundle_test.sh
bash native/m3b3/fsr4/tests/run_hxk_runtime_test.sh artifacts/model-k-ps5/model-k-w32-1280x720-2560x1440.hxbin
```

---

## 4. Generating External FSR4 Packs (`F4PS5B01`)

The unified canonical build (`bash tools/helixsr/build_canonical.sh`) keeps FSR4 weights and shaders **out of the ELF** by extracting `fsr4-f8-lite.f4bin` and `fsr4-f8-full.f4bin` from your own local upstream ViceFX F8 ELF (`artifacts/ps5-fsr4-control/vicefx-f8.elf`) and generating the matching offset/hash table (`fsr4_f4_data.h`) during the build:

```bash
# Runs automatically inside bash tools/helixsr/build_canonical.sh,
# or invoke directly into a local artifacts directory:
PYTHONPATH="$PWD/tools/helixsr" python3 -B -c \
  'import pathlib, sys, f8_tables; f8_tables.generate_f8(external=True, comparison=pathlib.Path(sys.argv[1]))' \
  "$PWD/artifacts/external-f8-heap"
```

This writes:
- `artifacts/external-f8-heap/fsr4-f8-lite.f4bin`
- `artifacts/external-f8-heap/fsr4-f8-full.f4bin`
- `artifacts/external-f8-heap/fsr4_f4_data.h` (gitignored, consumed only during the local ELF build)

> Because the compiled ELF pins the exact sizes and FNV-64 hashes of `fsr4-f8-lite.f4bin` and `fsr4-f8-full.f4bin`, always deploy the `.f4bin` pair generated alongside your ELF.

---

## 5. Copying Packs to the PS5 & Using the Shader Cache

Transfer your locally generated files to the PS5 over FTP (using `ftpsrv` on port 2121 and `tools/helixsr/ps5ctl.py`, or any FTP client):

```powershell
# Example: Model E NT16 (720p -> 1440p), Model K (720p -> 1440p), and FSR4 external packs
python -B tools/helixsr/ps5ctl.py put artifacts/model-e-nt16/model-e-w32-1280x720-2560x1440.hxbin /data/helixsr/model-e-w32-1280x720-2560x1440.hxbin
python -B tools/helixsr/ps5ctl.py put artifacts/model-k-ps5/model-k-w32-1280x720-2560x1440.hxbin  /data/helixsr/model-k-w32-1280x720-2560x1440.hxbin
python -B tools/helixsr/ps5ctl.py put artifacts/external-f8-heap/fsr4-f8-lite.f4bin               /data/helixsr/fsr4-f8-lite.f4bin
python -B tools/helixsr/ps5ctl.py put artifacts/external-f8-heap/fsr4-f8-full.f4bin               /data/helixsr/fsr4-f8-full.f4bin

# Optional LSFG 3.1 and LS1 packs, generated separately on your PC
python -B tools/helixsr/ps5ctl.py put out/lsfg/lsfg.pack /data/ps5-lsfg/lsfg.pack
python -B tools/helixsr/ps5ctl.py put out/lsfg/ls1.pack /data/ps5-lsfg/ls1.pack
```

### In-game activation & shader cache behavior
1. Close the game, send `helixfx-external.elf` (or `vicefx-latest.elf` via `tools/helixsr/send_ps5.ps1` / Windows Control Center) to port 9021, and launch the game.
2. Open the in-game menu (`L1 + R1 + touchpad`) → **Upscaling** → choose **`HELIXSR E`**, **`HELIXSR E FAST`**, **`HELIXSR K`**, **`FSR4-SOLIZ`**, or **`FSR4`**, and set **Game TAA under FSR4** to **`SKIP`**.
3. **On-disk shader cache (`/data/ps5-framegen-cache/<driver-build>/`):**
   - The **first** time you select an upscaler on a new ELF build, the PS5 compiles its compute pipelines and stores the compiled binaries on disk (up to `64 MiB`).
   - Subsequent switches and launches load straight from the warm cache in fractions of a second (verified on base PS5: `HX_1440p` 16/16 in ~10–30 ms, `HXK_1440p` 34/34 in `~249 ms`, `P5h_33` 14/14 in `~271 ms`).
   - Cache entries from older driver builds are pruned automatically, and if the game terminates during a compile or within the first 120 frames, the next launch clears and rebuilds the cache cleanly.
   - To disable caching for diagnostics, create `/data/ps5-fg-no-shader-cache` before launch. Deleting `/data/ps5-framegen-cache/` is always safe.
4. **Replacing a bundle:** if you swap an `.hxbin` or `.f4bin` file for one with a different memory footprint, restart the game so the startup header probe recalculates the VRAM reservation.

---

## 6. Further Documentation
- [Workspace & build commands](helixsr/workspace.md)
- [Sandbox `nullfs` self-mount details](helixsr/shadowmount.md)
- [Model K runtime & reflection notes](helixsr/k-runtime.md)
