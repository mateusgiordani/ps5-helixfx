<sub>This is a fork of <a href="https://github.com/windystrife/ps5-vicefx">windystrife/ps5-vicefx</a>. In this repo we focus on running user-provided DLSS / BYOF upscaling models on the PS5.<br>Independent community project with no affiliation with or endorsement by NVIDIA, AMD, or Sony. Zero proprietary weights, shaders, or DLLs are distributed (strict BYOF). All trademarks belong to their respective owners.</sub>

# ps5-helixfx

**ps5-helixfx** is a community **GPL-3.0** fork of **[windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx)** (built on **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)**) focused on running user-provided **HelixSR Model E**, **HelixSR Model K**, and external **FSR4** neural upscalers on jailbroken PS5 consoles through a **strict Bring Your Own File (BYOF)** runtime — with **no ShadowMount+ dependency**.

One unified payload ELF (`helixfx-external.elf`, built with `NODLL=1`) provides **HELIXSR E**, **HELIXSR K**, **FSR4-SOLIZ LITE**, **FSR 4.1.2 Full**, and **MOTION / FSR3 / LSFG** frame generation side by side, with zero proprietary models, shaders, or DLLs embedded in Git or in the binary.

---

## Visual Showcase

Side-by-side PS5 captures, 2x/3x zoomed crops, and visual comparisons across Model E, Model K, FSR4 Full, and Game TAA:

👉 **[mateusgiordani/helixsr-ps5-showcase](https://github.com/mateusgiordani/helixsr-ps5-showcase)**

---

## What This Fork Brings

- **No ShadowMount+ required (`nullfs` self-mount):** Built-in sandbox mounting (`native/one/sandbox_mount.inc`) dynamically discovers `/mnt/sandbox/<TITLE_ID>_<SUFFIX>/app0`, mounts `/data` into `<SANDBOX>/data` with a bidirectional R/W probe, coexists idempotently if ShadowMount+ or etaHEN already mounted it, and performs a clean `unmount()` before `SceLncService::EndAppMount` with zero leftover mounts or processes.
- **Strict BYOF architecture (`NODLL=1`):** Zero DLSS, HelixSR, FSR4, or `Lossless.dll` binaries are stored in Git or embedded in the ELF. Models live externally under `/data/helixsr/` (and optional `Lossless.dll` under `/data/ps5-lsfg/`).
- **HelixSR Model E BYOF (`HXPS5B01`):** All 6 resolution pairs (`720p/1080p/1440p → 1440p/4K`) compiled for **Wave32 + Fast FMA32 + SPIR-V 1.6 Nontemporal (`NT16`)**, hardware-validated on a base PS5.
- **HelixSR Model K BYOF (`HXPS5K01`):** **Wave32 + Fast FMA32**, D1 wave-id patch (`21 × s_bfe`, `0 LEFT`), set 0 `binding 32` push-constant collision fix in SPIR-V reflection, `PS5VK_MAX_EXTENT_2D=8192`, and dynamic 6-pair discovery. Hardware-validated at `720p → 1440p` both with FG OFF and with **`MOTION x2` FG ON locking 60 FPS** on a base PS5 (`720p → 4K` experimental with FG OFF).
- **External FSR4 Lite / Full (`.f4bin`), chunked streaming & shader cache:** `f4_stream.h` streams model parts without holding full weights in RAM, and `shader_cache.h` caches compiled PS5 Vulkan pipelines on disk (`/data/ps5-framegen-cache/`), freeing **+104 MiB** of RAM and cutting warm chain reloads to `<0.3 s`.

---

## PS5 Benchmarks & Image Quality (`GTA VI`, Base PS5, `720p → 1440p`)

Measured on a base PS5 (`CFI-1014A`, `1280x720 → 2560x1440`, SDR, RCAS Sharpness OFF, `fsr4-skip-taa` ON / TAA `0.00 ms`, `0` skipped frames / `0` errors across settled 15 s windows):

| Upscaler | GPU Time (15 s avg) | Real FPS (FG OFF) | Chain VRAM (320 MiB pool) | Sharpness (`Lap` MID) | Fine Detail (Fence / Foliage) | Night Sand Dark Outliers (`<0.5`) | Visual Highlight |
|---|---:|---:|---:|---:|---:|---:|---|
| **HelixSR Model E (NT16)** | **~2.05–2.09 ms** *(3.68–3.73 ms night pier)* | **46.2 fps** | **142.5 MiB** (16 kernels) | 58.01 | 389.94 | 5,332 | Fastest and lightest neural upscaler; organic foliage and strong sharpness |
| **FSR4 Full (`P5h_33`)** | 4.00–4.48 ms | 45.4 fps | 149.7 MiB (14 kernels) | 50.48 | 403.20 | 1,561 | Cleanest night sand under flashlight and brightest distant point lights |
| **HelixSR Model K (`HXPS5K01`)** | 5.10–5.40 ms *(4.72–4.80 ms w/ FG ON)* | 44.0–45.5 fps *(**29.98 → 59.96 fps** w/ FG ON)* | 263.7 MiB (34 kernels) | **60.26** | **564.74** | **1,507** *(−71.7% vs E)* | **Leader in sharpness & subpixel geometry** (chain-link fence, distant piers, hair); runs **60 FPS locked with `MOTION x2` FG ON** (`178 MiB` FG pool, `118+ MiB` free kernel RAM) |
| **Game TAA** *(baseline)* | native | 46.2 fps | 0 MiB | 32.97 | 178.19 | 3,354 | Soft/blurry fine detail and distant lights |

---

## Quickstart

### 1. Download the PS5 payload ELF
Download the latest release assets from **[Releases](https://github.com/mateusgiordani/ps5-helixfx/releases)**:
- `helixfx-external.elf` — standalone payload (catches the next launch)
- `helixfx-external-auto.elf` — resident auto-launcher (arms every launch until reboot)
- Verify with `SHA256SUMS.txt`.

### 2. Prepare and copy your own BYOF packs
Generate and validate your local `.hxbin` (Model E / Model K) and `.f4bin` (FSR4) packs from your own files using the standalone **[ps5-helixfx-packer](https://github.com/mateusgiordani/ps5-helixfx-packer)** repository and **[docs/BYOF-GUIDE.md](docs/BYOF-GUIDE.md)**.

Copy only the packs you want to your PS5 over FTP:

| PS5 Path | Feature |
|---|---|
| `/data/helixsr/model-e-w32-<in>-<out>.hxbin` | **HELIXSR E** (6 pairs, Wave32 + NT16) |
| `/data/helixsr/model-k-w32-1280x720-2560x1440.hxbin` | **HELIXSR K** (`720p → 1440p`, FG OFF & FG ON; `720p → 4K` experimental FG OFF) |
| `/data/helixsr/fsr4-f8-lite.f4bin`, `fsr4-f8-full.f4bin` | **FSR4-SOLIZ LITE** / **FSR 4.1.2 Full** |
| `/data/ps5-lsfg/Lossless.dll` | **LSFG** generator *(optional — `MOTION` and `FSR3` need no DLL)* |

### 3. Send and play (no ShadowMount+ required)
1. Make sure the game is closed on your jailbroken PS5 (with ELF loader on port `9021` and `kstuff` running).
2. Send `helixfx-external.elf` (or `helixfx-external-auto.elf`) to port `9021`.
3. Launch the game and load your save — `/data` is mounted into the game sandbox automatically and unmounted cleanly on exit.
4. Open the in-game menu with **L1 + R1 + touchpad** → **Upscaling** → select **`HELIXSR E`**, **`HELIXSR K`**, **`FSR4-SOLIZ`**, or **`FSR4`**, and set **Game TAA under FSR4** to **`SKIP`**.

---

## Building from Source & Documentation

See **[BUILD.md](BUILD.md)** for PS5 SDK / toolchain setup, then run from WSL/Linux:

```bash
bash tools/helixsr/build_canonical.sh
```

- **[docs/BYOF-GUIDE.md](docs/BYOF-GUIDE.md)** — complete BYOF layout, filenames, local packing, verification, and shader cache guide
- **[docs/helixsr/shadowmount.md](docs/helixsr/shadowmount.md)** — sandbox `nullfs` self-mount architecture and clean-boot test results
- **[docs/helixsr/k-runtime.md](docs/helixsr/k-runtime.md)** — Model K BYOF runtime, reflection (`binding 32`), and RADV/PS5 validation
- **[docs/helixsr/workspace.md](docs/helixsr/workspace.md)** — repository map, memory budgets, and build targets
- **[docs/technical.md](docs/technical.md)** & **[docs/fsr3.md](docs/fsr3.md)** — ViceFX hook, pacing, and FSR3 architecture

---

## Credits & License

Built on the open-source foundations of **[windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx)**, **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)**, **[lonewolf0622/HelixSR](https://github.com/lonewolf0622/HelixSR)**, **[Mihawk-99 / PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)**, **[john-tornblom / ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)**, **lsfg-vk**, **Mesa / RADV / ACO**, and the PS5 homebrew community.

See **[CREDITS.md](CREDITS.md)** for full project and contributor acknowledgments.

Licensed under **GPL-3.0-or-later** — see **[LICENSE](LICENSE)**.
