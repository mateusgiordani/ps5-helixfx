# HelixFX / PS5-HelixSR Roadmap: `v1.2` → `v2.0`

This document tracks the incremental release plan from **`v1.2`** to **`v2.0`** for running user-provided BYOF upscalers (**DLSS Model E**, **DLSS Model K**, **FSR4 Lite/Full**) and **MOTION / FSR3 / LSFG** frame generation on the PS5 via the ViceFX runtime.

> **Project constraints (unchanged across all releases):**
> - **Strict BYOF:** Zero proprietary weights, shaders, or DLLs are committed or redistributed. All packs (`.hxbin`, `.f4bin`, `Lossless.dll`) are generated locally by the user from files they own.
> - **GPL-3.0 & upstream cleanliness:** Preserve GPL-3.0 headers and keep upstream ViceFX files cleanly separated where possible.
> - **32 MiB early module region budget:** Maintain > 6 MiB free headroom in `check_hx_region.py` so the module loads cleanly inside `reghook`'s pre-allocated region on both base PS5 and PS5 Pro.

---

## Release Overview

| Release | Focus | Headline Deliverables |
|---|---|---|
| **`v1.2`** | **Critical Stability & Zero `.bss` Conflicts** | Zero-byte `.bss` overlap with VI-Patch 1.9.5; atomic boot with zero toggle flicker / spurious banners; complete `mvfg_destroy()` teardown reset for live FG cycles. |
| **`v1.3`** | **MOTION & UI-Mask Polish** | 3-state UI-mask (`OFF / ON / DEBUG`), 40 ms UI-mask cadence / stale-mask guard, `pan_fix`, Large Minimap protection, and Clean MOTION preset. |
| **`v1.4`** | **VRR Pacer, HDR Settle & Loader Web UI** | VRR-aware frame pacer, HDR format-settle protection on boot/mode switch, and Loader Web UI on port `8111` with QR code for phone/LAN control. |
| **`v1.5`** | **1.x Wrap-up & Evaluation Gate** | Final `1.x` stabilization, expanded Model K real-world traces/profiles, and architectural evaluation of **LSFG 4.0 BYOF** and **XRS** (cross-resolution / upscaler integration). |
| **`v1.6` – `v1.9`** | **Native GTA VI Settings Menu (Beta)** | Iterative beta integration of HelixFX controls directly inside GTA VI's native Settings UI, with safe coexistence with VI-Patch and XML patches via `user_patches.inc` (`.bss` reservation & dynamic row registration). |
| **`v2.0`** | **Major Release** | Production-ready native GTA VI Settings menu, full coexistence with VI-Patch / community XML patches, finalized BYOF pipeline, VRR pacer, and clean MOTION/K/E UX. |

---

## `v1.2` / `v1.2.1` — Critical Stability, Zero `.bss` Conflicts, Focus FG & `LOCK 60 FG` *(implemented & hardware-verified on PS5)*

### 4. `v1.2.1` — Focus FrameGen (`L3+R3`) & Adaptive `LOCK 60 FG` MOTION *(hardware-verified on PS5 Base)*

- **Focus FrameGen ON by default (`f4q-focus-fg`):** `g_f4q_focus_fg` now defaults to `true` (opt-out via `/data/ps5-fg-f4q-focus-fg-off`) so Frame Generation stays running smoothly through GTA VI Focus (`L3+R3` / `focus-mid`), paired with `UL_FX_GLOBAL = MV_PUB_ADDR + 0x90` (`0xE7C5790`) + dedicated-memory `fx own` (zero yellow/purple artifacts).
- **Adaptive **`LOCK 60 FG`** mode (`MODE_LOCK60_FG`, `/data/ps5-fg-lock60-fg`):** Uncaps real rendering up to 60 fps (`GT_STEP_PATCHED`) and paces MOTION using a per-frame 60 Hz phase accumulator (`l60_gen ∈ {0, 1}`, exact fractional `t ∈ [0.20, 0.80]`), locking display output to **60.00 Hz** on both 60 Hz and 120 Hz screens with zero extra VRAM (verified live on PS5 Base with Model K `720p → 1440p`: **`39.90 real → 59.37–60 fps total`** at `59.94 Hz`).
- **Strict MOTION / FSR3 gating:** MOTION is strictly `×2`-only and exclusively selectable in **`LOCK 60 FG`**; leaving `LOCK 60 FG` or picking `×3`/`×4` automatically switches Generator to **FSR3**.

### 1. Bug C — Zero `.bss` Overlap with VI-Patch 1.9.5

In `v1.1.0`, three HelixFX/ViceFX data structures in the eboot `.bss` tail (`0xE7C54E8 .. 0xE7C8000`) overlapped VI-Patch 1.9.5's fixed memory slots:

| Region / Structure | `v1.1.0` Range | `v1.2` Range | Size | VI-Patch 1.9.5 Conflict |
|---|---|---|---|---|
| `MV_PUB_ADDR` / `VA_PUB` (`mv_pub` + `UL_FX_GLOBAL` at `+0x90`) | `0xE7C5500 .. 0xE7C55D8` | **`0xE7C5700 .. 0xE7C57D8`** (`UL_FX_GLOBAL` = `MV_PUB_ADDR + 0x90` = `0xE7C5790`) | `0xD8` (216 B) | **Was colliding** with VI-Patch state (`0xE7C5500 .. 0xE7C5518`) every world frame → **0 B overlap** (48 B guard above `0xE7C56D0`) |
| `VA_ALLOC_DATA` (`alloc_shared`) | `0xE7C7000 .. 0xE7C7258` | **`0xE7C5800 .. 0xE7C5A58`** | `0x258` (600 B) | **Was colliding** with first 88 B of VI-Patch `ctx` (`0xE7C7200 .. 0xE7C72C0`) → **0 B overlap** (1,448 B free before `0xE7C6000`) |
| `VA_REG_DATA` (`reg_shared` write) | `0xE7C6000 .. 0xE7C7368` (`0x1368` B) | **`0xE7C6000 .. 0xE7C6B00`** (`REG_H2_END` = `0xB00` B) | `0xB00` (2,816 B) | **Was clobbering** Gyro Aim (`0xE7C6B00 .. 0xE7C6C10`), VI-Patch `ctx` (`0xE7C7200 .. 0xE7C72C0`), and `rowtab[0..1]` (`0xE7C72C0 .. 0xE7C7368`) → **0 B overlap** |
| `STAGE_VA_SHARED` (`stage_shared`) | `0xE7C6C40 .. 0xE7C6D38` | `0xE7C6C40 .. 0xE7C6D38` (unchanged) | `0xF8` (248 B) | Cleanly between Gyro Aim (`0xE7C6C10`) and VI-Patch `ctx` (`0xE7C7200`) |
| `GPB_SLOT` / `VA_COUNT` | `0xE7C7F10 .. 0xE7C7F20`, `0xE7C7FF8 .. 0xE7C8000` | Unchanged | 16 B, 8 B | Cleanly clear of Weather Fix (`0xE7C7F00..0xE7C7F08`) and FOV live (`0xE7C7F80..0xE7C7F88`) |

> **Note on opt-in upstream features (`patch-seriesx` / `patch-gamegfx-full`):** `SSK_KEYHIT` (`0xE7C7BF0..0xE7C7BF4`) and `SS3_OLD` (`0xE7C7C00..0xE7C7E0F`) are OFF by default and already auto-yield via `seriess.inc` (`ss_words_taken()`) whenever an active XML/VI-Patch entry targets `0xE7C7C00+` (`rowtab` tail `0xE7C7BF0..0xE7C7C18`). All always-on HelixFX/ViceFX `.bss` regions have **0 bytes** of overlap with VI-Patch 1.9.5.

Additionally, `UP_KEEP[]` in `native/one/user_patches.inc` was narrowed from a single monolithic `0xE7C5500 .. 0xE7C8000` block to our exact sub-ranges (`UP_OUR_PUB`, `UP_OUR_ALLOC`, `UP_OUR_REG`, `UP_OUR_STAGE`, `VA_COUNT`), allowing VI-Patch / XML patches to use their own `.bss` regions without false rejections while keeping our live data strictly protected (`UP_OURS[]` / R10).

### 2. Bug A — Atomic Startup (Zero Toggle Flicker & Zero Spurious Banners)

- **Synchronous boot switch sync:** `menu_boot_sync()` runs synchronously inside `module_start()` right after `menu_hz_bringup()` and **before** `measure_refresh()`, `mvview_init()`/`ul_install()`, `f4_defer()`, and `write_setflip_got(&flip_hook)`.
- **Final initial live state:** `seed_initial_live_state()` initializes `g_gens`, `g_off_direct`, `g_np_off`, `g_period_ticks`, and `g_game_flip_rate` right before `flip_hook` arms, eliminating the initial `live: generated frames per real 1 -> 0` transition when FG is OFF.
- **No spurious boot banners or OS notifications:**
  - `menu_thread()` gates `"FRAME GEN STARTING"` and `"FRAME GEN ON"` strictly on FG actually requested/active, and clears stale startup banners if FG is OFF.
  - `"APPLYING CHANGES"` / `"RESOLUTION APPLIED"` banners only display for user-initiated menu changes (`g_menu_pick_t != 0`), while failure banners (`"CHANGE NOT APPLIED"`) always display.
  - `ps5fg.c` gates the `"Frame generation is loading..."` OS notification on `/data/ps5-fg-f4-fg` being present at launch.
- **Silent `Keep after restart` settle:** Launches at native 1440p so the live **Render resolution** (`1440P / 1080P / 720P`) menu row stays visible and switchable in all upscalers (Model K, Model E, FSR4, TAA), while boot-time resolution settle runs silently without flashing `"APPLYING CHANGES"` / `"RESOLUTION APPLIED"`.

### 3. Bug B — Complete `mvfg_destroy()` Teardown State Reset

In `native/m3b3/mvfg.inc`, `mvfg_destroy()` now resets all post-processing and UI-mask tracking state (`g_fg_post_sets`, `g_fg_post_pre`, `g_fg_uimask_on`, `g_fg_uim_passes`, `g_fg_uim_check_blocks`, `g_fg_uim_good_run`, `g_fg_uim_bad_run`, `g_fg_uim_fail_run`, `g_fg_uim_confirmed`, `g_fg_uim_distrust`, `g_fg_uim_rec`, `g_fg_uim_have`, `g_fg_uim_use`) so live `FG ON -> OFF -> ON` cycles start from a clean slate with zero stale UI-mask state or stale RCAS descriptor flags.

---

## `v1.3` — MOTION (`LOCK 60 FG`), Auto-FSR3 on `×3` & UI-Mask Polish

- **`LOCK 60 FG` mode (Adaptive Target-60 Hz MOTION):** Dedicated fractional-`t` adaptive frame-generation mode using MOTION (`gens ∈ {0, 1}`, exact `t = (T_out - t_A) / (t_B - t_A)`) to lock output smoothly to **60.00 Hz** even when real FPS fluctuates between 30–55 fps (e.g., Model K 720p→1440p at 35–41 fps).
- **Strict generator/mode gating:** Keep MOTION strictly **`×2`-only** (never `×3`) and scoped exclusively to **`LOCK 60 FG`** (hidden/unavailable in other modes). Selecting **`×3`** (or `40→120`) automatically switches Generator to **FSR3**.
- **3-state UI-Mask control:** `OFF` / `ON` / `DEBUG` cleanly persisted and hot-toggled without restarting.
- **40 ms UI-Mask cadence & stale-mask guard:** Stabilize mask refresh timing and eliminate stale-mask bleed across camera cuts and rapid menus.
- **`pan_fix`:** Mitigate fast horizontal camera-pan ghosting/disocclusion artifacts in MOTION.
- **Large Minimap protection:** Extend HUD/UI-mask heuristics so expanded/large minimap overlays never warp under generated frames.
- **Clean MOTION preset:** Curated default tuning profile pairing low-artifact disocclusion handling, UI-mask, and RCAS for `LOCK 60 FG` play.

---

## `v1.4` — VRR Pacer, HDR Settle & Loader Web UI

- **VRR Pacer:** Dynamic frame-delivery pacing tuned for VRR displays (48–120 Hz) to smooth mixed real/generated intervals without fixed-vblank judder.
- **HDR settle:** Wait for stable SDR/HDR display-buffer registration before locking overlay/banner conversion and UI-mask mode, preventing SDR↔HDR color flash on launch.
- **Loader Web UI (port `8111`) + QR code:** Lightweight embedded HTTP control panel served by the payload/launcher on LAN port `8111`, paired with an on-screen QR code so players can switch upscaler/FG/profiles/logs from a phone or PC browser without FTP.

---

## `v1.5` — 1.x Wrap-up, Extra Model K Traces & Evaluation Gate

- **1.x stabilization & telemetry wrap-up:** Consolidate fixes from `v1.2`–`v1.4` into a long-term stable `1.x` baseline before native-menu invasive hooks begin.
- **Expanded Model K traces:** Additional real-world GTA VI scenes (night, rain, fast driving, foliage, HDR) validating Model K BYOF (`HXPS5K01`) image stability and frametime consistency.
- **Evaluation gate — LSFG `.pack` BYOF & LPZ XRS Engine:** Technical feasibility study and prototype benchmarks for:
  - **LSFG `.pack` BYOF (LPZ Framegen / FGNG precompiled pack format, replacing raw `Lossless.dll`):** Precompiled shader `.pack` files built locally by the user (zero on-console `vkd3d-shader` translation overhead, supports LSFG 4.0); live generator switch via `mvfg_destroy()` teardown + `.pack` load (~2–4 s pause acceptable when selecting Lossless).
  - **XRS engine (from LPZ Framegen):** Evaluate XRS frame-generation quality, compute cost, and VRAM coexistence alongside Model K/E on PS5 Base and Pro.

---

## `v1.6` – `v1.9` — Native GTA VI Settings Menu (Beta)

- **Native Settings UI integration:** Expose HelixFX controls (Upscaler, Render/Output resolution, Frame Generation, MOTION/UI-Mask, VRR Pacer, Profiles) directly inside GTA VI's native Settings menu rather than relying solely on the custom overlay.
- **Safe coexistence with VI-Patch & community XML patches:**
  - Strict `.bss` isolation established in `v1.2` (`0xE7C7200..0xE7C7C18` stays 100% owned by VI-Patch `ctx`/`rowtab`).
  - Dynamic coordination through `user_patches.inc` so native menu row registration coexists cleanly with VI-Patch `"Unlock hidden settings"` and third-party XML patches without clobbering hooks or row tables.
- **Staged beta progression (`v1.6` read-only/probe → `v1.7` core toggles → `v1.8` full persistence + coexistence matrix → `v1.9` RC polish).**

---

## `v2.0` — Major Release

- Production-ready **native GTA VI Settings menu** with zero-conflict VI-Patch / XML coexistence.
- Complete BYOF upscaler & frame-generation stack (**Model E**, **Model K**, **FSR4 Lite/Full**, **MOTION**, **FSR3**, plus any `v1.5`-approved additions), **VRR Pacer**, **HDR settle**, and **Web UI (`:8111`)**.
- Full host test coverage, verified `check_hx_region.py` headroom, and reproducible canonical build pipeline.
