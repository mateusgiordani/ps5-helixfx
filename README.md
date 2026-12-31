<sub>This is a fork of <a href="https://github.com/windystrife/ps5-vicefx">windystrife/ps5-vicefx</a>. In this repo we focus on running user-provided DLSS / BYOF upscaling models on the PS5.<br>Independent community project with no affiliation with or endorsement by NVIDIA, AMD, or Sony. Zero proprietary weights, shaders, or DLLs are distributed (strict BYOF). All trademarks belong to their respective owners.</sub>

# ps5-helixfx

## Documentation & Navigation Index

| I want to… | Open |
|---|---|
| Choose between v1.5.0 (Slim) and v1.4.9 (Full) | [Releases](#helixfx-v150-and-v149) · [Finish choices](docs/MODELS-AND-MODES.md#v15-finish-choices) · [Guard limits](docs/GAME-SPECIFIC-FIXES.md#v15-f4w-guard) |
| Choose an upscaler, 4K finish or frame generator | [Models and modes](docs/MODELS-AND-MODES.md) |
| Fix night specks, compare native output or understand HUD protection | [GTA VI fixes on Base PS5](docs/GAME-SPECIFIC-FIXES.md) |
| Prepare my own packs | [BYOF guide](docs/BYOF-GUIDE.md) |
| Compare the same scene across modes | [Showcase results](docs/SHOWCASE-RESULTS.md) |
| Follow frame interpolation or the game's hooks | [FSR3](docs/fsr3.md) · [Technical notes](docs/technical.md) |
| Check release measurements and port decisions | [HelixSR port notes](docs/helixsr/README.md) |

## HelixFX v1.5.0 and v1.4.9

Two releases share the same upscaling and frame-generation code. **Both use the same file names, so check which one you are installing.**

| Release | Choose it if | Early region free |
|---|---|---:|
| [**v1.5.0 (Slim)**](https://github.com/mateusgiordani/ps5-helixfx/releases/tag/v1.5.0) | You want upscaling and frame generation. No Trainer, Look & World or Extras. | 7,264 KiB |
| [**v1.4.9 (Full)**](https://github.com/mateusgiordani/ps5-helixfx/releases/tag/v1.4.9) | You use Trainer, Look & World or Extras. This is the last release that includes them. | 6,848 KiB |

Slim leaves 416 KiB more free in the linked early region. This is space inside the payload, not GPU memory.

- **K HYBRID** now defaults to CR-SHARP at 4K: **5.25 ms** on Base PS5, against 5.66 ms with Lanczos2-AR, with 0 MiB extra VRAM. If camera pans shimmer, select Lanczos2-AR or use `/data/ps5-fg-hxk-finish-lanczos`.
- **E FAST** keeps Catmull-Rom at **3.24 ms**. CR-SHARP and Bilinear are also available, both at 3.16 ms. [Compare finishes and switches](docs/MODELS-AND-MODES.md#v15-finish-choices).
- **MOTION and FSR3** have faster resolve paths that need no extra pool. [Measurements and HDR limits](docs/MODELS-AND-MODES.md#v15-frame-generation).
- **F4W Guard for LSFG** is optional and off by default. It added **1.34 ms** of LSFG time in our test. [Requirements and limits](docs/GAME-SPECIFIC-FIXES.md#v15-f4w-guard).
- **Prism5 FSR 3.1.6** is an optional upscaler from [Prism5](https://github.com/HSgod/Prism5) that needs no pack: **2.35 ms** at 1080p to 4K. [How to turn it on](docs/MODELS-AND-MODES.md#prism5-fsr-316).

Live results come from the Slim test build, v1.5-rc1, from which both releases are made. The Full build has not had its own console run, and the final files add new version labels. [Results and open checks](https://github.com/mateusgiordani/helixsr-ps5-showcase/blob/main/RESULTS.md#helixfx-v150-and-v149)

## What changed in v1.4.8

If you use Trainer, World or Extras, move to [v1.4.9](#helixfx-v150-and-v149). It replaces v1.4.8 as the last Full release.

On Base PS5 (CFI-1014A, 12,438 MiB, FW 11.40), three GTA VI v1.4.8 RC1 sessions with stock game graphics recorded zero crashes and zero block build failures. At 1080p to 4K with frame generation off and the dark-spot fix on MED, **[HELIXSR E FAST](docs/MODELS-AND-MODES.md#helixsr-e-fast)** with Catmull-Rom averaged **3.14 ms** and **40.62 real FPS**. Unchanged direct HELIXSR E averaged **4.53 ms** and **38.32 real FPS**. These are sampled upscaler times and real frame rates in the tested scene.

For **HELIXSR E FAST**, install the existing Wave32 NT16 Model E pack that outputs **2560x1440**, even for 4K. Match the input to your render size (720p, 1080p or 1440p). For example, 1080p to 4K uses the 1080p → 1440p Model E pack. At 1440p output, FAST skips the finish. Direct HELIXSR E still uses the pack matching the final output.

In v1.4.8 at 4K, E FAST defaults to Catmull-Rom and [K Hybrid](docs/MODELS-AND-MODES.md#helixsr-k-hybrid) defaults to Lanczos2-AR. Select EASU explicitly to keep the old K Hybrid look. Optional LS1 uses your own LS1 pack and adds 42.2 MiB. If LS1 is unavailable, FAST falls back to Catmull-Rom and K Hybrid to EASU. Generate packs locally on your PC and transfer only the packs.

With frame generation off, Catmull-Rom E FAST to 4K averaged 2.60 ms at 720p (MED), 3.14 ms at 1080p (MED) and 3.04 ms at 1440p (filter bypass). With MOTION at 1080p to 4K, Catmull-Rom, Lanczos2-AR and LS1 averaged 3.21, 3.75 and 3.85 ms respectively. K Hybrid averaged 5.71 ms with default Lanczos2-AR and 5.98 ms with LS1.

- **[Dark-spot fix (hx_df v2.1)](docs/GAME-SPECIFIC-FIXES.md#dark-spot-fix)** switched live through OFF, LOW, MED and HIGH at 720p. At 1080p with FG off, MED minus OFF was +0.02 ms on FAST and +0.11 ms on direct E. These differences include sampling variation.
- **1440p native AA with E** averaged 2.69 ms and 30.63 real FPS with MOTION (0 MiB added to the 178 MiB pool). FSR3 on its own boot averaged 2.71 ms and 32.51 real FPS. Live pass 11 reported 0.0000% NaN/Inf motion vectors over 300 frames.
- **v15a banded menu overlay** uses 17.25 MiB of scratch memory, down 6.75 MiB. The host compared 424 SDR/HDR pictures with zero differences.
- **v146-zero-vip-overlap** uses `HXREG-LAYOUT/2`. The host compared 7 ranges against all 75 VI-Patch 1.9.5 reservations, including three Custom radio BSS ranges, and found 0 B of overlap. This checks addresses only.

[All 30 Base PS5 samples](https://github.com/mateusgiordani/helixsr-ps5-showcase/blob/main/RESULTS.md#base-ps5-rc1-measurements)

## Overview

**ps5-helixfx** is a community **GPL-3.0-only** fork of **[windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx)** (built on **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)**) **specialized for the Base PS5 (`CFI-1014A`, AMD Oberon GFX1013 — 36 CUs, 4 MiB L2, no Infinity Cache, 12,438 MiB direct memory)**, using both a real **Base PS5** and an **AMD BC-250** (RADV GFX1013) as primary profiling, shader-microbenchmark, and hardware-acceptance targets. It runs user-provided **DLSS upscalers built with HelixSR** — **Model E** (DLSS 3.7 CNN, Preset E) and **Model K** (DLSS 4 transformer, Preset K), both built from NVIDIA's DLSS SDK 310.7.0 DLL — plus external **FSR4** neural upscalers on jailbroken PS5 consoles through a **strict Bring Your Own File (BYOF)** runtime — with **no ShadowMount+ dependency** and **zero game graphics settings lowered**.

One unified payload ELF (`helixfx-external.elf`, built with `NODLL=1`) provides **HELIXSR E**, **HELIXSR E FAST**, **HELIXSR K**, **HELIXSR K HYBRID (`EASU` / `Lanczos2-AR` / `Catmull-Rom` / `Jinc2-AR` / `LS1` BYOF)**, **FSR4-SOLIZ LITE**, **FSR 4.1.2 Full**, and **MOTION / MOTION-X / FSR3 / LSFG 3.1 / LSFG 4.0 (`.pack` BYOF)** frame generation side by side, with zero proprietary models, shaders, or DLLs embedded in Git or in the binary.

---

## Visual Showcase

Side-by-side PS5 captures, 2x/3x zoomed crops, and visual comparisons across Model E, Model K, FSR4 Full, and Game TAA:

👉 **[mateusgiordani/helixsr-ps5-showcase](https://github.com/mateusgiordani/helixsr-ps5-showcase)**

---

## What This Fork Brings

- **No ShadowMount+ required (`nullfs` self-mount):** Built-in sandbox mounting (`native/one/sandbox_mount.inc`) dynamically discovers `/mnt/sandbox/<TITLE_ID>_<SUFFIX>/app0`, mounts `/data` into `<SANDBOX>/data` with a bidirectional R/W probe, coexists idempotently if ShadowMount+ or etaHEN already mounted it, and performs a clean `unmount()` before `SceLncService::EndAppMount` with zero leftover mounts or processes.
- **Strict BYOF architecture (`NODLL=1`):** Zero DLSS, HelixSR, FSR4, or Lossless Scaling DLL binaries are stored in Git or embedded in the ELF. Models live externally under `/data/helixsr/` (and optional user-generated packs under `/data/ps5-lsfg/`).
- **HelixSR Model E BYOF (`HXPS5B01`):** All 6 resolution pairs (`720p/1080p/1440p → 1440p/4K`) compiled for **Wave32 + Fast FMA32 + SPIR-V 1.6 Nontemporal (`NT16`)**, hardware-validated on a base PS5.
- **HelixSR Model K BYOF (`HXPS5K01`):** **Wave32 + Fast FMA32**, D1 wave-id patch (`21 × s_bfe`, `0 LEFT`), set 0 `binding 32` push-constant collision fix in SPIR-V reflection, `PS5VK_MAX_EXTENT_2D=8192`, and dynamic 6-pair discovery. Hardware-validated at `720p → 1440p` both with FG OFF and with **`MOTION x2` FG ON locking 60 FPS** on a base PS5 (`720p → 4K` experimental with FG OFF).
- **External FSR4 Lite / Full (`.f4bin`), chunked streaming & shader cache:** `f4_stream.h` streams model parts without holding full weights in RAM, and `shader_cache.h` caches compiled PS5 Vulkan pipelines on disk (`/data/ps5-framegen-cache/`), freeing **+104 MiB** of RAM and cutting warm chain reloads to `<0.3 s`.
- **New in `v1.4.5` — Full-Codebase Stability & Reset Safety Overhaul (`0` Crashes, `0.0 MiB` Leak Across Live Stress Qualification on Base PS5):**
  - **Eliminated the `720p ↔ 1080p` & live-reset crash (`upscale_live.inc`, `fsr4_f4.inc`, `loop_label_inline.inc`, `mvfg.inc`):** Active neural chains are now drained and released **before every requested game reset** (not only `R1`), with frame-boundary `UL_RESET_PENDING` arming, two-phase **FG-ON reset quiescence** (`F4Q_HOLD_RESET_PRE` pre-hold before chain drain, GPU marker/present/ES/LSFG retirement, render-thread reset gates in `inline_chain_into` & `es_size_hook`, deferred `lsfg_heap_reclaim`), and a VideoOut / registration-change reset guard.
  - **Fixed live `FG OFF → 4K` gate deadlock & `F4k` FG-OFF capture (`fsr4_f4.inc`, `fsr4_f4k.inc`, `fsr4_f4v.inc`):** Turning Frame Gen OFF live now properly reopens the 4K gate for `FSR3`, `LSFG 3.1`, and `LSFG 4.0`, and `F4k` captures now work cleanly on direct flips with FG OFF. Added `/data/ps5-fg-shot-clean` (`clean=1` in manifest, hiding stats/banner on the captured frame) and reliable capture staging ownership.
  - **Crash diagnostics & hardening (`lsfg_test.cpp`, `hx_bundle.h`, `lsfg4_chain.inc`, `helixsr_k_f4.inc`, `native/one/`):** Full `SIGSEGV`/`SIGBUS`/`SIGILL`/`SIGFPE` handler writing `ps5-lsfg-crash-diag.txt` with clean `SIG_DFL` hand-off; PSSR early-snapshot safe PM4 NOP + `size_seq` recycling; `lh_forget()` clearing stale HDR views across FG OFF→ON; strict BYOF bundle wrap/bounds checks (verified on 12 Model E packs, 3 Model K packs, and all LSFG/LS1 packs); reverse-order startup unwind; and `reg_shared` startup snapshot check.
  - **Live Base PS5 qualification (`CFI-1014A`, FW 11.40, zero game graphics lowered):** Zero crashes and **`0.0 MiB` memory leak** across 11 consecutive `FG OFF` resets (`766.4 / 761.7 MiB` exact), 5 consecutive `FG ON` (`LSFG 3.1`) resets (`655.2 / 650.5 MiB` exact), `6/6` `R1` live round-trips (`2.3–2.4 s` / `4.5–4.6 s`), live `LSFG 3.1 → LSFG 4.0 → MOTION → FSR3 → LSFG 3.1 → FG OFF` (`left=0`), `F4k` FG-OFF `6/6`, **`18/18` lossless 4K upscaler captures**, and **`Native K 720p → 4K`** (`HXK_720_2160`) — `6,960 KiB` early region free, linked `R16F`.
- **New in `v1.4.4` — Dual-Input (`720P` + `1080P`) Model K & K Hybrid (`+0.12 ms`, `37.0 → 59.9 fps`) & R1 Reset-Order Fix:**
  - Added full **`1920×1080 → 2560×1440`** Model K & K Hybrid support alongside `720p` (`+0.12 ms` GPU on Base PS5: `4.84–4.95 ms` Direct K at `37.0 → 59.9 fps`, `377.9 MiB` free; K Hybrid `1080p→4K` `5.19–5.91 ms` at `34.0–36.2 → 60.0 fps`), delivering **`5.9×` more legible fine text** (`53/84` vs `9/84` chars on BC-250 Oberon static/motion tests) with unchanged `208 / 236 / 280 MiB` pools.
- **New in `v1.4.3d` — Boot Crash Fix (`F4t`/`F4s` Mid-Reset Compile Race):**
  - Fixed an instant boot crash when launching with **`LSFG 3.1/4.0`** or **`FSR3`** and a non-4K saved upscaler (`Output 4K` OFF, e.g. `HELIXSR K 720p→1440p` on cold shader cache), where `f4t_poll()`/`f4s_poll()` started a synchronous multi-second shader compile concurrently with GTA VI's `game reset #1`. Both now defer cleanly while `ul_reset_open() || g_f4_reset_pending` is true (live-verified on Base PS5: exact cold-boot crash combo now completes cleanly at `43.21 → 60.50 fps`, `1.77 ms` LSFG, `382.6 MiB` free VRAM).
- **New in `v1.4.3c` — `R1` Direct True `ROCKSTAR NATIVE` A/B Compare (Survives Menu Close, 1-Reset Each Way):**
  - Pressing **`R1`** on the **Upscaling** page now switches the game directly to **true `ROCKSTAR NATIVE`** (`1440p TAA + Rockstar's 5-tap Catmull-Rom → 4K`, unhooking slot 10) **without touching your saved upscaler/render/output switches**, and **stays active when you close the menu** so you can inspect the full clean 4K screen (`ROCKSTAR NATIVE / COMPARE (R1 ENDS)` banner; `LSFG 3.1/4.0` keeps generating frames). Pressing **`R1`** again on Upscaling returns to your upscaler in **1 single reset** (`753 ms` live-verified on Base PS5; also ends cleanly on Upscaler/Render/Output pick change or `120 s` safety timeout). Live same-scene Base PS5 A/B (`LSFG 3.1`): `ROCKSTAR NATIVE` `28.90 ms` (`32.3 → 57.8 fps`) vs `HELIXSR K HYBRID` `23.37 ms` (`41.1 → 59.7 fps`, **`-5.53 ms` / `+8.8` real FPS**!).
- **New in `v1.4.3b` — `LS1` Linear Anti-Ringing Halo Fix (`0%` Overshoot, `0 ms` Overhead), Honest `ROCKSTAR NATIVE` + `NEEDS LSFG`, `Hybrid finish` Gate, Fast A/B & Reset Hardening:**
  - **`LS1` character/clothing halo fix (`hxk_ls1_post.comp`):** Removed the permissive `±25%` encoded luma margin (which amplified high-contrast edges by up to `5.3×` through inverse Reinhard) and added strict 2×2 encoded + linear RGB neighborhood clamping reusing the same 4 taps — cutting synthetic overshoot to **`0 / 5,376` pixels (`0%`)** at **zero extra GPU cost** (live Base PS5: `5.75–5.94 ms` chain + `1.67–1.73 ms` `LSFG 3.1`, `39.9 → 61.3 fps`).
  - **Honest `ROCKSTAR NATIVE` label & `NEEDS LSFG` hint (`menu_draw.h`, `menu.inc`):** `UPS_OFF` now displays **`ROCKSTAR NATIVE`** (lit cyan — clearly identifying Rockstar's shipped `1440p TAA + 1.5× Catmull-Rom → 4K` path; stats bar shows `NATIVE`; 100% backward compatible with `ups=off` / `upscaler=off`). Frame Gen checks the *running* generator and shows **`NEEDS LSFG`** on 1440p native when LSFG is available (live Base PS5 verified: **`ROCKSTAR NATIVE` + `LSFG 3.1` runs `32.7–33.1 → 59.3–59.6 fps`, `1.67 ms`, `599 MiB` free VRAM**). **`Hybrid finish`** is now greyed out (`HYBRID K OFF`) whenever any upscaler other than `HELIXSR K HYBRID` is selected.
  - **Fast A/B comparison & stability hardening (`ab_compare.h`, `upscale_live.inc`, `fsr4_f4.inc`):** **`60 s` warm hold** on same-size `GAME TAA` (live-verified `0` pool reload after 12 s), **1-press `R1` live compare** on the Upscaling page (zero switch mutation, auto-clears cleanly), **1-reset return** from `ROCKSTAR NATIVE → HELIXSR K HYBRID` (live-verified single **`741 ms`** reset instead of two!), **`0.6 s` Upscaler scroll debounce**, atomic **`ul_reset_open()`** guard deferring chain allocation/banners until both game reset bytes clear, and idle compiler-heap reclamation before refusing a pool on fragmentation.
- **New in `v1.4.3` — `LSFG 4.0` Dependency-Level Barrier Compaction (`301 → 72` Drains, `-43%` GPU Time!) & Live `Hybrid finish` Menu Row (`5` Finishes Tested on Base PS5):**
  - **`LSFG 4.0` `301 → 72` barrier compaction (`lsfg4_chain.inc`, `lsfg4_graph.h`, `fsr4_f4t.inc`):** Runtime level-safe transient aliasing + command-scoped PM4 drain compaction cuts **`-4,351` PM4 words/block** (`20,291 → 15,940`) using the existing LSFG 4.0 pack and unchanged `12 / 18 / 36 MiB` bounded pools (diagnostic opt-out `/data/ps5-fg-lsfg4-nobatch`). Live-verified on Base PS5: **`4K 25%`** dropped from `6.13–6.39 ms` → **`3.50 min / 3.61 avg / 3.98 p95 ms`** (`shared 5.31 → 2.54 ms`, **>2× faster!**; `37.3–37.5 → 60.23 fps`, `386.0 MiB` free VRAM, `33/33` warm cache hits in `27.6 ms`), and **`4K 33%`** (`/data/ps5-fg-lsfg4-flow33`, `18 MiB` pool) runs at **`4.16–4.22 ms`** (`36.10 → 59.51 fps`, `381.7 MiB` free VRAM) — faster at `33%` than `25%` was in `v1.4.2`!
  - **Upscaling → `Hybrid finish` menu row (`HELIXSR K HYBRID` `1440p → 4K`):** Choose live between **`EASU`** (default in v1.4.3, `5.53–5.65 ms`), **`LANCZOS2-AR`** (`5.63 ms`, `+0.77 dB` PSNR-Y over EASU, `0 MiB` extra), **`CATMULL-ROM`** (5-tap + separate bilinear alpha + non-negative HDR clamp, **`5.12–5.13 ms`**, **`-0.50 ms` faster** than EASU, `0 MiB` extra), **`JINC2-AR`** (`5.90 ms`, lowest `3.1%` max overshoot, `0 MiB` extra), and **`LS1`** BYOF (`5.98 ms`, `+3.45 dB` PSNR-Y, `280 MiB` pool, verified `0.0 MiB` leak across `EASU → LS1 → EASU`). First four switch **live on the next frame** with zero restart or extra VRAM!
- **New in `v1.4.2` — Live-Verified `LSFG 3.1` (`1.71 ms`, `+95 MiB` VRAM), Separate `LSFG 3.1` & `LSFG 4.0` Generator Entries, & `LS1` Performance Hybrid Finish (`+0.22 ms`, `+3.45 dB`):**
  - **`LSFG 3.1` (LSFG 3.1 pack, `HXLSFG01` ABI v1) live on Base PS5 (`1.68–1.74 ms` GPU!):** Fixed warm-cache compiler stack priming (`lsfg_heap_room` `max(freed, tail)`) and added a dedicated bounded `40 MiB` `VmaPool` (`35.4 MiB` used across 151 images + 16 buffers, zero leak on `F4e` retirement). Live-verified on Base PS5 at **`1.68–1.74 ms` GPU** (`~1.0–1.7 ms` faster than `MOTION-X`!), **`76/76` disk shader cache hits in `41.9 ms`**, **`422.6 MiB` free VRAM** beside `Model K Hybrid` (`40.48 → 60 fps`) and **`248.6 MiB` free VRAM** beside **Native Model K `720p → 4K`** (`34.32 → 59.71 fps`)!
  - **`LSFG 4.0` (LSFG 4.0 pack, `HXLSFG01` ABI v2) as a separate Generator menu entry:** Generator row now cleanly offers **`MOTION` → `FSR3` → `LSFG 3.1` → `LSFG 4.0`** with exclusive flag persistence (`/data/ps5-fg-lsfg` / `/data/ps5-fg-lsfg4`). Offline `pack_lsfg4.py` packs all 33 validated SPIR-V shaders (`401..432` + 10-bit HDR `404` variant, `431` `R8 → R16F`) from your own Steam 3.3.0.0 Lossless Scaling DLL; `lsfg4_chain.inc` plays the aliased linear graph inside a tiny **`12 MiB` pool (`8.1 MiB` used at `4K 25%`, `1×1` scratch `-31.6 MiB` bit-identical)**, live-verified on Base PS5 (`34.16 → 60.60 fps`, `386.0 MiB` free VRAM, `33/33` disk cached; dependency-level barrier grouping tracked for `v1.4.3`).
  - **`LS1` Performance Spatial Finish (LS1 pack, `HXLS1001`) + GPL Linear-HDR Wrapper for `HELIXSR K HYBRID`:** Opt-in `/data/ps5-fg-hxk-ls1` + LS1 pack (sharpness 2 default, `0..4` supported, automatic fallback to `EASU`). Measured **`+3.45 dB` PSNR-Y** and lower temporal flicker (`1.63%` vs `2.05%`) over `EASU` on BC-250 Oberon, and live-verified on Base PS5 at **only `+0.22 ms` over `EASU`** (`5.74–5.84 ms` chain vs `5.54–5.62 ms`), running **`40.08 → 60 fps` with `LSFG 3.1` and `378.5 MiB` free VRAM**.
- **New in `v1.4.1` — `HELIXSR K HYBRID` (`236 MiB`, `41 → 60.5 fps` at 4K), Model K `--ro-weights` (`-5.58%` bit-exact) & `-16 MiB` Exposure Shrink (`410 MiB` Native Model K 4K + FG live on Base PS5!):**
  - **`HELIXSR K HYBRID` as a dedicated Upscaler (`hxk_easu_4k.comp`, `236 MiB` pool):** Runs DLSS Model K `720p → 1440p` (`R16F`) followed by a single 12-tap edge-adaptive Lanczos2 **EASU `1440p → 4K`** spatial finish pass (`0.807 ms` on BC-250 Oberon, `2,884 B` Wave32 ISA, `0` extra raw views, native 4K game post-FX & HUD) — hardware-verified on Base PS5 at **`41.00 real → 60.52 total fps`** (`5.48–5.72 ms` chain, `gpu 23.15 + gfg 2.71 ms`, **`327.3 MiB` free VRAM**). Standard **`HELIXSR K`** stays cleanly scoped up to `1440P` (`208 MiB`), with `/data/ps5-fg-hxk-native-4k` unlocking experimental native **`720p → 4K`** (`410 MiB`).
  - **Model K `--ro-weights` (Binding 14 `NonWritable`+`Restrict` + `GLK_INV`):** Moves static Model K weight tables out of the writable arena SSBO into a dedicated read-only binding (`ro_weights.py` / `pack_hxkbin.py --ro-weights`), converting vector loads to scalar `s_buffer_load` (`-41%` to `-78%` VMEM loads, **`-5.58%` bit-exact** across `7,680/7,680` CRC32C checks on BC-250 Oberon) with an `ACQUIRE_MEM` (`GLK_INV`) at block start for safe live model switching. Backward compatible with existing packs.
  - **Proven `-16 MiB` Exposure Buffer Shrink & Optional `hxk-tiled` Diagnostic:** Shrunk Model K's two `8.29 MB` exposure buffers to `64 KiB` (`426 → 410 MiB` at native 4K, `252 → 236 MiB` Hybrid, `224 → 208 MiB` at 1440p — **`-144 MiB` total reclaimed** since `v1.3.1`!). Enabled **native Model K `720p → 4K` + `MOTION-X` `LOCK 60 FG`** to run live on Base PS5 at **`34.16 real → 59.54 total fps`** (`9.52–9.59 ms` K 4K chain, `157.3 MiB` free VRAM).
  - **Clean-room `v1.5` Native Settings foundation (`native/one/hxtab_build.h`):** Landed host-verified GPL-3.0 chained `GX_SITE` / `GT_SITE` builders (coexisting with VI-Patch 1.9.5, `0 B` `.bss` overlap) ahead of `v1.5` overlay retirement (`+24 MiB` VRAM).
- **New in `v1.4.0` — Per-Pass DEFLATE SPIR-V (`+880 KiB` early region), Oberon GPU Phase 2 (`-40%` `PASS 8` / `-45%` `PASS 11` / `-16–24%` `FSR3`), `HXLSFG01` `.pack` BYOF, Live Generator Switch & O(1) `sw_cache`:**
  - **DEFLATE SPIR-V (`pack_spv.py`, `spv_inflate.h`):** Compresses embedded MOTION/FSR3/EASU SPIR-V modules at staging time and inflates on demand with CRC verification — early region jumps to **`7,040–7,056 KiB` free** (`25,728 KiB` mapped) and the ELF shrinks by `~900 KiB`.
  - **Oberon GPU Phase 1 & 2 (`v1.3.3`–`v1.4.0`):** `PASS 6` Vulkan specialization + static fast path, `PASS 12` batched reads (`9.5×` faster on BC-250), `PASS 8` `2×2` Guard (`-39–40%` on BC-250), `PASS 11` `32×8` `uimask` (`-39–45%` on BC-250), and `FSR3` resolve specialization (`-16–24%`, SDR fits 32 KiB L1 I-cache). Live Base PS5 FG cost dropped from `~5.49 ms` (`v1.3.2`) → **`2.71–3.42 ms`**.
  - **`HXLSFG01` Lossless `.pack` BYOF + `f4sc_scope` Cache + `F4FG_LIVE_SWITCHING`:** Offline `pack_lsfg.py` packer + streaming `lsfg_byof.inc` (`0` Lossless Scaling DLL / `vkd3d-shader` symbols in the ELF), disk-cached LSFG pipelines, and F4e-drained live cross-generator switching without restarting the game.
  - **O(1) `sw_cache.h` (512 FNV-1a entries, `0` repeated `stat()` misses on PS5) & 4K boot-fragmentation fix (`f4q_4k_hold`).**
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
  - **Live Trainer / Script Ticks & Look Tick (no reboot):** The external payload (`ps5fg.c` / `ps5fg_auto.c`) watches `/data/ps5-fg-trainer` and `/data/ps5-fg-look` at 1 Hz (non-blocking; `0` bytes of the game executable touched while OFF) and installs hooks on demand in `≤1 s`, paired with atomic live gates (`ON LIVE` / `CLOCK ONLY`).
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

## Base PS5 `4K60` Benchmarks & Native GTA VI `1440p → 4K` Upscaler Analysis (`v1.4.1`–`v1.4.3`)

Live measurements on **Base PS5 (`CFI-1014A`, Oberon GFX1013, firmware 11.40)** with **`helixfx-external.elf` `v1.4.1`–`v1.4.3`** and **zero game graphics settings lowered** (same parked world scene, SDR, `Game TAA = SKIP` `0.00 ms` under neural upscalers, `LOCK 60 FG` at `59.94 Hz`):

### What Rockstar natively uses for `1440p → 4K`
A live GPU command-buffer capture (`dcbdump-deep` + `tools/helixsr/scale_trace.py`) in native **`1440P QUALITY` (`GAME TAA`, FG OFF)** identified the exact final scaling pass writing `2560×1440` (post-tonemap) directly into the `3840×2160` display scanout buffer right before 4K HUD/UI composition:
- **Algorithm:** Single-pass **5-tap Catmull-Rom Bicubic** pixel shader (`5` bilinear `image_sample_lz` taps arranged in a cross — top, left, center, right, bottom — dropping the 4 corner taps of a 9-tap bicubic grid; **125 instructions** total).
- **Trade-off:** Ultra-fast (`~0.2–0.3 ms` estimated), **purely isotropic** (no edge-direction steering, no `min/max` anti-ringing clamp), applied **after tonemapping** (so the entire post-FX chain runs at `1440p`, then stretches `1.5×` to `4K` before the 4K HUD).

### Base PS5 Live `4K` Comparison (Zero Game Graphics Lowered)

| Mode on Base PS5 (`CFI-1014A`) | Internal → Output | Upscaler Chain GPU | Total Frame GPU + FG | FPS (Real → Total) | Upscaler Pool / Free VRAM | Scaling & Image Quality Characteristics |
|---|---|---:|---:|---:|---:|---|
| **Native Game `1440P QUALITY`** *(baseline, FG OFF)* | `2560×1440 → 3840×2160` | Game TAA + 5-tap Catmull-Rom | `28.52 ms` *(no FG)* | `35.05 fps` | `0 MiB` | Native `1440p` post-FX + isotropic 5-tap Catmull-Rom (`125` insns, no edge steering or anti-ringing); 4K HUD. |
| **Native DLSS Model K `4K` + `LSFG 3.1`** *(`--ro-weights`, LSFG 3.1 pack, `v1.4.2`)* | `1280×720 → 3840×2160` | **`9.57–9.74 ms`** | **`27.49 + 1.71 ms`** | **`34.32 → 59.71 fps`** | **`410 + 110 MiB` / `248.6 MiB` free** | Full Transformer 4K reconstruction + **`1.71 ms` LSFG 3.1** (`-1.12 ms` FG & **`+91.3 MiB` more free VRAM** than `MOTION-X`!). |
| **`HELIXSR K HYBRID` (`LS1`) + `LSFG 3.1`** *(LS1 pack + LSFG 3.1 pack, `v1.4.2`)* | `1280×720 → 1440p → 3840×2160` | **`5.74–5.84 ms`** | **`23.28 + 1.74 ms`** | **`40.08 → 59.3–60 fps`** | **`280 + 110 MiB` / `378.5 MiB` free** | Model K `1440p` + **`LS1` Performance + GPL linear-HDR wrapper** (`+3.45 dB` PSNR-Y over EASU for only **`+0.22 ms`** on PS5!). |
| **`HELIXSR K HYBRID` (`EASU`) + `LSFG 3.1`** *(LSFG 3.1 pack, `v1.4.2`)* | `1280×720 → 1440p → 3840×2160` | **`5.54–5.62 ms`** | **`23.14 + 1.74 ms`** | **`40.48 → 59.3–60 fps`** | **`236 + 110 MiB` / `422.6 MiB` free** | Highest Base PS5 VRAM headroom (`358.0 MiB` largest contiguous block) + `1.74 ms` 4K frame gen. |
| **`HELIXSR K HYBRID` (`EASU`) + `LSFG 4.0`** *(LSFG 4.0 pack, `4K 25%`, `72` drains, `v1.4.3`)* | `1280×720 → 1440p → 3840×2160` | **`5.42–5.65 ms`** | **`23.47 + 3.61 ms`** | **`37.3–37.5 → 60.2 fps`** | **`236 + 82 MiB` / `386.0 MiB` free** | **`301 → 72` barrier compaction (`-2.7 ms`, `-4,351` PM4 words)**; `8.1 MiB` aliased network; `4K 33%` runs at `4.16–4.22 ms` (`381.7 MiB` free). |
| **`HELIXSR K HYBRID` (`Catmull-Rom` / `Lanczos2-AR` / `Jinc2-AR`) + `LSFG 4.0`** *(`v1.4.3`, live-switched)* | `1280×720 → 1440p → 3840×2160` | **`5.12` / `5.63` / `5.90 ms`** | **`+ 3.55–3.64 ms`** | **`37.2–38.0 → 60 fps`** | **`236 + 82 MiB` / `386.0 MiB` free** | Live 1-frame finish switching (`0 B` extra VRAM): Catmull-Rom (`-0.50 ms`), Lanczos2-AR (`+0.77 dB`), Jinc2-AR (`3.1%` min overshoot). |
| **Native DLSS Model K `4K` + `MOTION-X`** *(`--ro-weights`, `R16F`, `v1.4.1`)* | `1280×720 → 3840×2160` | **`9.52–9.59 ms`** *(linear)* | **`27.38 + 2.83 ms`** | **`34.16 → 59.54 fps`** | **`410 + 178 MiB` / `157.3 MiB` free** | Full Transformer temporal reconstruction natively at `4K` + native `4K` post-FX & HUD — **faster frame GPU than native `1440P QUALITY` while locking `~60 fps` with FG!** |
| **`HELIXSR K HYBRID` (`EASU`) + `MOTION-X`** *(`--ro-weights`, `R16F`, `v1.4.1`)* | `1280×720 → 1440p → 3840×2160` | **`5.48–5.72 ms`** | **`23.15 + 2.71 ms`** | **`41.00 → 60.52 fps`** | **`236 + 178 MiB` / `327.3 MiB` free** | Transformer `1440p` reconstruction + 12-tap edge-adaptive Lanczos2 EASU with `min/max` anti-ringing in 16-bit linear HDR before `4K` post-FX & HUD. |
| **DLSS Model E `1080p → 4K`** *(`v1.4.0` + `MOTION-X`)* | `1920×1080 → 3840×2160` | `4.27–4.50 ms` | `26.64 + 3.42 ms` | `34.10 → 60.41 fps` | `320 MiB` / `177.3 MiB` free | Higher native `1080p` input with CNN reconstruction at `4K`; lighter than native K 4K but softer micro-detail than Model K. |

*Note on `hxk-tiled` (`64KB_R_X` storage tiling on Base PS5): live A/B testing measured `9.78 ms` tiled vs `9.59 ms` linear at native Model K 4K (`+0.16 ms` and `+8 MiB`), so `linear` remains the default and `/data/ps5-fg-hxk-tiled` stays an opt-in diagnostic.*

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

For release packaging, follow [BUILD.md](BUILD.md) to copy the two local `vicefx-external*.elf` outputs to their `helixfx-external*.elf` release names and create `SHA256SUMS.txt`. Publish only those three release files. Keep the standalone filename unchanged for catalog discovery and refresh the tag, URL, date and checksum.

</details>

### 2. Prepare and copy your own BYOF packs
Generate and validate your local `.hxbin` (Model E / Model K) and `.f4bin` (FSR4) packs from your own files using the standalone **[ps5-helixfx-packer](https://github.com/mateusgiordani/ps5-helixfx-packer)** repository and **[docs/BYOF-GUIDE.md](docs/BYOF-GUIDE.md)**.

Follow the [BYOF installation guide](docs/BYOF-GUIDE.md) for destination names. Transfer only the packs you need.

| User-built pack | Feature |
|---|---|
| Model E, matching input and output | **HELIXSR E** (6 pairs, Wave32 + NT16) |
| Model K, 720p → 1440p | **HELIXSR K** (`720p → 1440p`, `208 MiB`) & **HELIXSR K HYBRID** (`720p → 1440p + EASU → 4K`, `236 MiB`, supports `--ro-weights`) |
| Model K, 720p → 4K | **HELIXSR K Native 4K** (`410 MiB`, `--ro-weights`, opt-in via `/data/ps5-fg-hxk-native-4k`) |
| FSR4 Lite, FSR4 Full | **FSR4-SOLIZ LITE** / **FSR 4.1.2 Full** |
| LSFG 3.1 pack | **LSFG 3.1** generator *(optional `HXLSFG01` ABI v1 BYOF pack via `pack_lsfg.py` — `MOTION`, `MOTION-X`, and `FSR3` need no pack)* |
| LSFG 4.0 pack | **LSFG 4.0** generator *(optional `HXLSFG01` ABI v2 BYOF pack via `pack_lsfg4.py`; `72`-drain compacted in `v1.4.3`)* |
| LS1 pack | **LS1 Performance** `Hybrid finish` *(optional `HXLS1001` BYOF pack via `pack_ls1.py`)* |

### 3. Send and play (no ShadowMount+ required)
1. Make sure the game is closed on your jailbroken PS5 (with ELF loader on port `9021` and `kstuff` running).
2. Launch the installed **HelixFX** in Payload Manager before each game launch. For manual installation, send the chosen ELF to port `9021` once instead.
3. Launch the game and load your save — `/data` is mounted into the game sandbox automatically and unmounted cleanly on exit.
4. Open the in-game menu with **L1 + R1 + touchpad** → **Upscaling** → select **`HELIXSR E`**, **`HELIXSR K`**, **`FSR4-SOLIZ`**, or **`FSR4`** (**Game TAA** now defaults to **`SKIP`** automatically when a neural upscaler is active).

---

## Building from Source & Documentation

Start with a Git checkout on Linux or WSL2. The canonical build requires an external PSBC tree (`HX_PSBC`, default `$HOME/psbc`) with the matching opengnm-psbc RADV compiler source, Vulkan headers and make rules. Supply `artifacts/PS5SX2`, `artifacts/ps5-build/toolchain`, the legacy Model E test packs and the pinned F8 ELF as detailed in [BUILD.md](BUILD.md). The public checkout alone cannot reproduce the binaries. The BYOF build uses `NODLL=1` and requires no Lossless DLL.

```bash
NODLL=1 bash tools/helixsr/build_canonical.sh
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

The combined HelixFX work is **GPL-3.0-only**. See [LICENSE](LICENSE). Keep individual copyright and SPDX notices intact, including upstream GPL-3.0-or-later grants. The combined license reflects GPL-3.0-only components such as `hxk_bundle.h` and `hx_finish.inc`.
