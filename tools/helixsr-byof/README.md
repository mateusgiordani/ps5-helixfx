# HelixSR BYOF (Bring Your Own File) for ViceFX on PS5

This directory contains the open-source tooling and build instructions for running **NVIDIA DLSS Model E** (via [HelixSR](https://github.com/lonewolf0622/HelixSR)) in ViceFX on a jailbroken PS5 **without embedding any proprietary weights, shaders, or DLLs in the repository or in the PS5 payload ELF**.

## How BYOF works

1. The compiled PS5 payload (`vicefx-helixsr-byof.elf`) contains **zero** DLSS weights and **zero** HelixSR shaders.
2. On your PC, you prepare your own local HelixSR 3.4.1 `--vulkan` build (from your own NVIDIA DLSS 310.7.0 DLL) and pack one or more resolution bundles (`HXPS5B01`, `.hxbin`) using [`pack_hxbin.py`](pack_hxbin.py).
3. Copy your `.hxbin` file(s) to `/data/helixsr/` on your PS5:
   - `/data/helixsr/model-e-1920x1080-2560x1440.hxbin` (1080p → 1440p)
   - `/data/helixsr/model-e-1280x720-2560x1440.hxbin` (720p → 1440p)
   - `/data/helixsr/model-e-2560x1440-2560x1440.hxbin` (1440p native AA)
   - `/data/helixsr/model-e-2560x1440-3840x2160.hxbin` (1440p to 4K)
   - `/data/helixsr/model-e-1920x1080-3840x2160.hxbin` (1080p → 4K)
   - `/data/helixsr/model-e-1280x720-3840x2160.hxbin` (720p → 4K)
4. Launch the payload, open the in-game ViceFX menu (`L1 + R1 + touchpad`), go to **Upscaling**, select **`HELIXSR E`** and set **Game TAA** to **`SKIP`**.

At startup, ViceFX probes `/data/helixsr/` (reading only the 88-byte header of each present `.hxbin` file) and reserves VRAM only for the resolution pairs you actually installed. Missing pairs safely fall back to `GAME TAA`.

## Building the clean BYOF PS5 ELF

From WSL (after setting up the PS5 toolchain per `BUILD.md`):

```bash
bash toolchain/fsr4/build-helixsr-byof-wsl.sh
```

This builds `native/one/vicefx-helixsr-byof.elf` with:
- `G6_FSR4_F4=1 G6_HELIXSR_BYOF=1 G6_HELIXSR_BYOF_ONLY=1 G6_FSR4_FG=1 NODLL=1`
- Zero embedded DLSS/HelixSR/FSR4/Lossless binaries.

If you also have upstream FSR4 `native/m3b3/fsr4/fsr4_f4_data.h` generated locally, set `G6_HELIXSR_BYOF_ONLY=0` to build a combined payload with `FSR4-SOLIZ`, `FSR4`, and `HELIXSR E` (BYOF) side by side.

## Build Model E profiles on Windows

Use a trusted local HelixSR 3.4.1 Model E Vulkan build. The capture helper executes
the DLL on your PC. Use only your own generated packs, since they contain GPU code.
The external loader was tested at 1920x1080 to 2560x1440 on a base PS5.
Profile switching and live 4K were subsequently observed on the same console.

Install Python 3.10+, MinGW-w64 g++ (64-bit), Vulkan headers and drivers, and
the public NGX headers. Keep MinGW on PATH. From the repository root in PowerShell,
set the two include paths to the directories containing vulkan/vulkan.h and
nvsdk_ngx_vk.h. Keep the DLL and output directory outside the repository.

```powershell
$vk = 'C:\SDK\Vulkan\Include'
$ngx = 'C:\SDK\NGX\include'
$out = Join-Path $HOME 'HelixSR-local'
New-Item -ItemType Directory -Force $out | Out-Null
g++ -std=c++17 -O2 -I $vk -I $ngx tools/helixsr-byof/reference.cpp "$env:SystemRoot\System32\vulkan-1.dll" -o "$out\capture.exe"
python tools/helixsr-byof/from_dll.py "$out\helixsr.dll" --capture-exe "$out\capture.exe" -o $out
```

Without a profile argument the command builds 1080p to 1440p. Append
`--profile all` to build all six profiles, or use one of `720-1440`,
`1080-1440`, `1440-1440`, `720-2160`, `1080-2160`, `1440-2160`.
The native AA profile requests NGX DLAA at equal input and output dimensions.
The base PS5 logged live insertion for all six profiles in one session.
The equal-resolution profile uses the native AA request. Temporal quality
during repeated resolution switches is still under investigation.

The command captures a baseline, two jitter probes and a reset probe in a temporary
directory. It removes unused images, folds staging copies and runs the same C++
parser as the console before copying the result to the output directory.
Compare the reported SHA-256 with the transferred file if you suspect corruption.
Checksums do not establish the origin of GPU code.

For an existing capture with compact, jitter-a, jitter-b and reset subdirectories,
use the commands below. Python verification covers the header, memory estimate,
size and payload checksum. Run the native helper for the graph checks.

```bash
python3 tools/helixsr-byof/pack_hxbin.py <local-capture-dir> -o <out-dir>
python3 tools/helixsr-byof/pack_hxbin.py --verify <out-dir>/model-e-1920x1080-2560x1440.hxbin
```

Run `capture.exe --verify <file.hxbin>` for native validation. Exit code zero indicates success.

## Other BYOF packers (Model K, LSFG 3.1, LSFG 4.0, LS1)

Each script validates its output before publishing and refuses to overwrite its own input:

```bash
# Model K (single resolution directory -> single .hxbin, or --all -> output directory)
python3 tools/helixsr-byof/pack_hxkbin.py <capture-dir> <kernels-dir> <out-file.hxbin> [--ro-weights]
python3 tools/helixsr-byof/pack_hxkbin.py --all <captures-root> <kernels-dir> <out-dir> [--ro-weights]

# LSFG 3.1 (ABI 1, requires Lossless.dll 3.1–3.2; Steam 3.3 uses LSFG 4.0 below)
python3 tools/helixsr-byof/pack_lsfg.py --dll <Lossless.dll> --ls-version 3.1 --out <lsfg.pack>

# LSFG 4.0 (ABI 2, Steam 3.3+ Lossless.dll; optional --inspect <lsfg4.pack>)
python3 tools/helixsr-byof/pack_lsfg4.py --dll <Lossless.dll> --out <lsfg4.pack>

# LS1 Performance K Hybrid finish (ABI 1, Steam Lossless.dll; optional --inspect <ls1.pack>)
python3 tools/helixsr-byof/pack_ls1.py --dll <Lossless.dll> --out <ls1.pack>
```

External tools: `spirv-val` (optional in `pack_lsfg.py`, reported in summary) and DXIL/DXBC-to-SPIR-V tooling where required by the packer. On POSIX, `pack_lsfg.py` stages via a private temporary file (`0600`), while `pack_lsfg4.py`, `pack_ls1.py`, and `pack_hxbin.py` publish with normal umask-derived permissions via atomic `os.replace`.

Never commit `.hxbin` files, `.pack` files, `helixsr.dll`, `Lossless.dll`, weights, or SPIR-V shaders — they are gitignored and local-only.

## Loading, shader cache and errors

- The first load of a model compiles its shaders on the console. The compiled code is kept in
  `/data/ps5-framegen-cache/<driver build>/` (at most 64 MiB), so later loads can read it back. Create
  `/data/ps5-fg-no-shader-cache` before launch to turn this off. Deleting the directory is always safe.
- If the game ends while a model is loading or in its first 120 frames, the next launch empties the cache and compiles
  again. Entries of other driver builds are removed at launch. A damaged entry is compiled again and replaced.
- The Upscaler row shows the progress while a model loads, or why it did not load. GAME TAA shows meanwhile. To retry,
  pick GAME TAA and then the model again.
- A model file replaced by one with another memory size needs a game restart.
- Each load writes one `LOAD` line to the FSR4 log: total time, shaders cached and compiled, cache, file and memory
  times, the longest step.

Host tests (Linux): `native/m3b3/fsr4/tests/run_shader_cache_test.sh`, `run_chain_load_test.sh`,
`run_build_tick_test.sh` and `native/m3b3/tests/run_heap_test.sh`.

## Experimental live frame generation

The BYOF-only build reserves a frame store for live switching at 1440p,
including when Frame gen starts OFF. For a dedicated 4K session, save
Output 4K with Keep after restart ON, a live upscaler selected and Frame gen
OFF. The next launch skips the frame store to prioritize upscaling. Enabling
frame generation in that session may require a restart. With both requested,
ViceFX checks available memory and may hold the output or release the store.
MOTION and FSR3 require no upscaler files. LSFG and FSR4 are skipped.

Install your own bundles before launch. HELIXSR E becomes selectable when
any supported bundle passes the header check. The help lists input heights
for the selected output, or the alternative output when none match.
The game uses TAA for an unmatched pair. Full validation occurs on load.

Start with Frame gen OFF at 1080p to 1440p. In one session try ON, MOTION,
FSR3, MOTION, OFF and ON. Check the worker log for generated frame counts
and the F4 log for generator activation. The x3 and x4 memory layouts may
still require restarting. Live toggling awaits hardware validation.

## Temporal stability test

The worker keeps the initialization slot pending until the render thread
inserts it. The F4 log records the build number, sequence and retry count
after that insertion. This is CPU-side confirmation, not a GPU completion
timestamp. Compare the same scene at 720p to 1440p before and after switching
to native 1440p and back. Wait for the READY message after each change.

On the base console with HELIXSR E selected and no FG store, the Upscaling
page replaces the unavailable FG capture action with HelixSR jitter.
The four sign modes can be tested live. Changing the sign resets temporal
history on the next insertion. Keep other variables fixed while comparing.
