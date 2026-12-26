<sub>This is a fork of <a href="https://github.com/windystrife/ps5-vicefx">windystrife/ps5-vicefx</a>. In this repo we focus on running user-provided DLSS / BYOF upscaling models on the PS5.<br>Independent community project with no affiliation with or endorsement by NVIDIA, AMD, or Sony. Zero proprietary weights, shaders, or DLLs are distributed (strict BYOF). All trademarks belong to their respective owners.</sub>

# ps5-helixfx

**ps5-helixfx** is a community **GPL-3.0** fork of **[windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx)** (built on **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)**) focused on running user-provided **DLSS upscalers built with HelixSR**, supporting **Model E** (DLSS 3.7 CNN, Preset E) and **Model K** (DLSS 4 transformer, Preset K), both built from NVIDIA's DLSS SDK 310.7.0 DLL, plus external **FSR4** neural upscalers, on jailbroken PS5 consoles through a **strict Bring Your Own File (BYOF)** runtime — with **no ShadowMount+ dependency**.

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
- **New in `v1.3.2` (includes `v1.3.1`) — Model K `R16F` (`-56 / -126.6 MiB`), `heap.cpp` leak fixes, 4K Gate/Menu fixes, `FSR3` `LOCK 60 FG`, `Game TAA = SKIP` default & live `MOTION-X`:**
  - **Model K `R16F` history (`-56 MiB` at 1440p / `-126.6 MiB` at 4K):** Enabled `VK_FORMAT_R16_SFLOAT` storage in `driver/ps5vk_image.c` and switched Model K's 2× history pair to `R16F` (`~224 MiB` at 1440p, `~426 MiB` at 4K; opt-out `/data/ps5-fg-hxk-rg16f`).
  - **Heap & teardown hardening (`heap.cpp`, `fsr4_f4.inc`, `mvfg.inc`):** Fixed map-failure rollback, unchecked `unmap`/`release` returns, alignment overflow guards, ported upstream `6e95586` bounded spare chunks (`4–32 MiB`) with lock-free telemetry and spare/held budget return on reclaim, plus in-order GPU label-progress escape and safe quarantine on neural/FG/ES drain, per-tuple memory admission, and no silent pool spill.
  - **4K Gate, Resets & honest Menu (`fsr4_f4.inc`, `upscale_live.inc`, `menu.inc`, `menu_draw.h`):** 4K Gate keeps `Render: 1080P` with FG ON (no longer bounces to `1440P`), Output `4K` reopens after FG refusal or live OFF, skipped redundant same-size launch reset (`-0.85 s`), replaced `"ON: NEEDS 1080P"` with **`"SET RENDER 1080P"`** (clarifying Output stays 4K), added honest refusal / `NOT ENOUGH MEMORY` display, and `BELOW 30 FPS: 60 HZ NOT LOCKED` overlay hint.
  - **`Game TAA = SKIP` default (`-3.2 ms`) & `FSR3` `LOCK 60 FG` fix:** Neural upscalers now default to `Game TAA: SKIP` (opt-out `/data/ps5-fg-fsr4-run-taa`) with bounded 8-call / 1 s warm-up on planned hand-backs; `FSR3` gains a prime-only mode on `l60_skip` frames (fixing `LOCK 60 FG` starvation above 30 fps) and `LOCK 60 FG` preserves explicit `LSFG`/`FSR3` picks.
  - **Post-TAA `MVC_TAG` guard & live side-by-side `MOTION-X` (`v1.3.1`, `mvfg.comp`, `menu.inc`):** Restored resolution-scaled `MVC_TAG` overwritten-MV/depth guard (catching post-TAA Adrenaline/bleeding/stamina passes cleanly) and added **`MOTION-X`** live beside **`MOTION`** in `LOCK 60 FG` (`0 B` extra VRAM, no restart: FGNG `hold_fix 9`, localized car-shell depth guard, localized emissive taillight protection, shared `r18` taps, and `PASS 1` x2-only clear).
- **New in `v1.3.0` — Focus (`L3+R3`) fix, `LOCK 60 FG` even-stride pacing, MOTION/UI-Mask polish & PS5 Pro pool slice:**
  - **Focus (`L3+R3`) & FX gating (`fx_class.h`, `upscale_live.inc`, `mvview.inc`):** Per-frame FX class ring (`PLAIN / MID / HELD / NOBLOCK / RESET / FXCHG`) routes unstable upscaler/transition frames to `skip_gen` (`bgens=0`) with zero FG restart, paired with `ps5vk_flush_cpu_cache()` on rewritten 32-byte GPU descriptors and fail-closed `g_mv_seq` seqlocked reads. Verified clean on Base PS5 for Focus (`L3+R3`). *(Adrenaline, bleeding, and low-stamina screen filters remain a known issue tracked for `v1.3.1`.)*
  - **`LOCK 60 FG` even-stride pacing (`l60_pace.h`):** Switched `LOCK 60 FG` generated frames to `t = 0.5f` (zero extra GPU cost; opt-out `/data/ps5-fg-l60-phase-t`), fixing `t < 0.5` shader fallbacks pulling from previous frame `A`, plus `l60_slot_ticks()` (`E1`), `g_fg_nomotion`-safe skip routing (`E2`), `late_drop` debt feedback (`E3`), and explicit per-block `t` (`E6`).
  - **MOTION & UI-Mask polish + Pro pool (`mvfg.comp`, `menu.inc`, `heap_pool.h`):** Added `pan_fix` (FGNG default bits `2+8`, opt-out `/data/ps5-fg-nopanfix`), Large Minimap `1.38×` protection (`PASS 7`), 40 ms UI-mask max-age + `CUT/STALE/relocate` stale-mask guard (`ON / OFF / DEBUG` labels), **`CLEAN MOTION`** built-in preset + `lock60-fg` preset persistence fix (`MP_MAXNAMES=6`), upstream `58cd1a0` `PASS 9` near-wall Character Guard fix, and upstream `6dac77d` PS5 Pro `224 MiB` pool slice (`heap_pool.h`, base PS5 unchanged).
- **New in `v1.2.1` — Zero VI-Patch `.bss` conflicts, Focus FrameGen & adaptive `LOCK 60 FG`:**
  - **Zero `.bss` overlap with VI-Patch 1.9.5:** Relocated `MV_PUB_ADDR` (`0xE7C5700`), `UL_FX_GLOBAL` (`0xE7C5790`, fixing `L3+R3` Focus artifacts), and `VA_ALLOC_DATA` (`0xE7C5800`), capped `VA_REG_DATA` at `REG_H2_END` (`0xE7C6B00`, clear of Gyro Aim and VI-Patch `ctx`/`rowtab`), and narrowed `UP_KEEP[]` to exact sub-ranges. Coexists cleanly with VI-Patch (`Weather fix` + `Unlock hidden settings`).
  - **Atomic boot & complete `mvfg_destroy()` reset:** `menu_boot_sync()` and `seed_initial_live_state()` run before the flip hook (zero `live: 1 → 0` flicker), startup/resolution banners are gated cleanly, native `1440p` launch preserves `Render resolution` (`1440P / 1080P / 720P`), and `mvfg_destroy()` clears all post-process and UI-mask state cleanly.
  - **Focus FrameGen (`L3+R3`) & adaptive `LOCK 60 FG`:** Focus FrameGen (`f4q-focus-fg`) is ON by default. New **`LOCK 60 FG`** mode runs a per-frame 60 Hz phase accumulator (`l60_gen ∈ {0, 1}`, fractional `t ∈ [0.20, 0.80]`) that interpolates `~35–45` real FPS smoothly to a locked **`60 FPS`** on base PS5 (`HelixSR K 720p→1440p`: `39.90 real → 59.37–60 total`, `gfg=4.80 ms`). **`MOTION`** is strictly `×2`-only and scoped to **`LOCK 60 FG`** — leaving `LOCK 60 FG` or picking `×3`/`×4` auto-switches to **`FSR3`**.
- **New in `v1.1.0` — Live toggles without reboot & major RAM/VRAM savings:**
  - **Live Trainer / Script Ticks & Look Tick (no reboot):** The external payload (`ps5fg.c` / `ps5fg_auto.c`) watches `/data/ps5-fg-trainer` and `/data/ps5-fg-look` at 1 Hz (non-blocking; `0` bytes of `eboot.bin` touched while OFF) and installs hooks on demand in `≤1 s`, paired with atomic live gates (`ON LIVE` / `CLOCK ONLY`).
  - **Live Frame Generation ON/OFF (no reboot) + safe F4e teardown:** Starts with `0 MiB` allocated when FG is OFF; toggling `Frame gen: ON` live clears stale `gens0`, auto-promotes `Mode` if needed, and builds the `178 MiB` diet store on demand (`HelixSR K + MOTION x2` running at `30 → 60 fps` with **`224 MiB` free** on a base PS5); toggling `OFF` drains via F4e (`g_present_done` + GPU `*g_label`), runs `mvfg_destroy()` + `vmaDestroyPool` (`left=0`), and returns the full **`178 MiB`** immediately to the kernel.
  - **Up to `+348 MiB` more free RAM/VRAM & `+6 MiB` early region headroom:** Dynamic per-chain `g_f4.pool` (`0 MiB` on Game TAA, `160 MiB` Model E, `280 MiB` Model K), `lsfg_heap_reclaim()` + menu double-alloc fix (`144 → 64 MiB` module heap), lazy `14.1 MiB` `mvview` capture buffer, and `g_worker_stack` trimmed `8 → 2 MiB` (**`6,256 KiB` free** in the 32 MiB early region, up from `144 KiB`).

---

## Why?

You may be wondering why anyone would run DLSS on a PS5. Honest answer: because it's cool.

---

## PS5 Benchmarks & Image Quality (`GTA VI`, Base PS5, `720p → 1440p`)

Frozen-scene showcase capture (daylight pier, fixed camera, no game restart between modes) on a base PS5 with `helixfx-external.elf` (`s8.105`): `1280x720 → 2560x1440`, SDR, FG OFF, RCAS Sharpness OFF, color grade OFF, `fsr4-skip-taa` ON (TAA `0.00 ms` under every neural upscaler), settled 15 s windows, `0` errors / `0` build fails / `0` skipped frames in every mode.

| Upscaler | Upscaler GPU (min–avg) | Real FPS (FG OFF) | Chain VRAM (320 MiB pool) | Sharpness, global (`Lap`) | Distant bridge ROI (`Lap`) | Notes |
|---|---:|---:|---:|---:|---:|---|
| **HelixSR Model E (NT16)** | **1.98–2.03 ms** | **46.96 fps** | **142.5 MiB** (16 kernels) | 93.91 | 102.19 | Fastest and lightest; sharper than FSR4 Full in every region at half its cost |
| **FSR4 Full (`P5h_33`)** | 4.00–4.12 ms | 46.53 fps | 149.7 MiB (14 kernels) | 72.70 | 100.50 | Clean and stable; softer micro-detail than E and K |
| **HelixSR Model K (`HXPS5K01`)** | 5.04–5.20 ms | 43.66 fps | 263.7 MiB (34 kernels) | **120.70** (3.08× TAA) | **186.31** (4.74× TAA) | Sharpest in all four regions; thin cables and siding resolved best |
| **HelixSR Model K + `MOTION x2` FG ON** | 4.72–4.80 ms | **29.98 → 59.96 fps** | 263.7 MiB + 178 MiB FG pool | — | — | Locked 60 FPS output (separate FG-ON session) |
| **Game TAA** *(baseline)* | native | 47.27 fps | 0 MiB | 39.23 | 39.31 | Soft fine detail; distant cables mostly lost |

`Lap` is Laplacian variance (high-frequency energy, higher = sharper); it is not a fidelity score and also rises with aliasing. Full per-region numbers, method and pack details: **[docs/SHOWCASE-RESULTS.md](docs/SHOWCASE-RESULTS.md)**.

---

## Quickstart

### 1. Download the PS5 payload ELF
In [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager), add the [PS5 Frame Generation catalog](https://github.com/mateusgiordani/ps5-framegen-payloads) as a custom repository using this URL:

`https://github.com/mateusgiordani/ps5-framegen-payloads/releases/latest/download/payloads.json`

Install **HelixFX**. The Manager verifies the standalone ELF against the catalog SHA-256. Model packs and DLLs stay external. Continue with step 2.

For manual installation, download the latest release assets from **[Releases](https://github.com/mateusgiordani/ps5-helixfx/releases)**:
- `helixfx-external.elf` — standalone payload (catches the next launch)
- `helixfx-external-auto.elf` — resident auto-launcher (arms every launch until reboot)
- Verify with `SHA256SUMS.txt`.

<details>
<summary>Release maintainers</summary>

The canonical build (`bash tools/helixsr/build_canonical.sh`) writes both ELFs and `SHA256SUMS.txt` under `artifacts/external-f8-heap/`. Run `sha256sum -c SHA256SUMS.txt` there. Attach only those three files to a new stable release. Keep the standalone filename unchanged so the catalog can select it and refresh the tag, URL, date and checksum. Never upload the entire build directory.

</details>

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
2. Launch the installed **HelixFX** in Payload Manager before each game launch. For manual installation, send the chosen ELF to port `9021` once instead.
3. Launch the game and load your save — `/data` is mounted into the game sandbox automatically and unmounted cleanly on exit.
4. Open the in-game menu with **L1 + R1 + touchpad** → **Upscaling** → select **`HELIXSR E`**, **`HELIXSR K`**, **`FSR4-SOLIZ`**, or **`FSR4`** (**Game TAA** now defaults to **`SKIP`** automatically when a neural upscaler is active).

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
