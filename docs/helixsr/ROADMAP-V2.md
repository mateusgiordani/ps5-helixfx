# HelixFX / PS5-HelixSR Roadmap: `v1.2` → `v2.0`

## v1.4.8 qualification

**HelixFX v1.4.8 is the final full release with Trainer, World and Extras.** Keep this version if you use those features. The plan for v1.4.9 Slim and v1.5 focuses on upscaling and frame generation.

On Base PS5 (CFI-1014A, 12,438 MiB, FW 11.40), three GTA VI RC1 sessions with stock game graphics recorded zero crashes and zero block build failures. At 1080p to 4K with frame generation off and the dark-spot fix on MED, **HELIXSR E FAST** with Catmull-Rom averaged **3.14 ms** and **40.62 real FPS**. Unchanged direct HELIXSR E averaged **4.53 ms** and **38.32 real FPS**. These are sampled upscaler times and real frame rates in the tested scene.

With frame generation off, Catmull-Rom E FAST to 4K averaged 2.60 ms at 720p (MED), 3.14 ms at 1080p (MED) and 3.04 ms at 1440p (filter bypass). With MOTION at 1080p to 4K, Catmull-Rom, Lanczos2-AR and LS1 averaged 3.21, 3.75 and 3.85 ms respectively. K Hybrid averaged 5.71 ms with default Lanczos2-AR and 5.98 ms with LS1.

- **Dark-spot fix (hx_df v2.1)** switched live through OFF, LOW, MED and HIGH at 720p. At 1080p with FG off, MED minus OFF was +0.02 ms on FAST and +0.11 ms on direct E. These differences include sampling variation.
- **1440p native AA with E** averaged 2.69 ms and 30.63 real FPS with MOTION (0 MiB added to the 178 MiB pool). FSR3 on its own boot averaged 2.71 ms and 32.51 real FPS. Live pass 11 reported 0.0000% NaN/Inf motion vectors over 300 frames.
- **v15a banded menu overlay** uses 17.25 MiB of scratch memory, down 6.75 MiB. The host compared 424 SDR/HDR pictures with zero differences.
- **v146-zero-vip-overlap** uses `HXREG-LAYOUT/2`. The host compared 7 ranges against all 75 VI-Patch 1.9.5 reservations, including three Custom radio BSS ranges, and found 0 B of overlap. This checks addresses only.

[All 30 live samples](README.md#base-ps5-rc1-measurements).

## Release plan

This document tracks the incremental release plan from **`v1.2`** to **`v2.0`** for running user-provided BYOF upscalers (**DLSS Model E**, **DLSS Model K**, **FSR4 Lite/Full**) and **MOTION / FSR3 / LSFG** frame generation on the PS5 via the ViceFX runtime.

> **Project constraints (unchanged across all releases):**
> - **Base PS5 Specialization (`CFI-1014A`, AMD Oberon GFX1013):** Engineered and tuned specifically for Base PS5 (`36 CUs`, `4 MiB` L2, no Infinity Cache, `12,438 MiB` direct memory) using both a real Base PS5 and an **AMD BC-250** (shared Oberon GFX1013 silicon) as primary profiling and hardware-acceptance targets — with **zero game graphics settings lowered**.
> - **Strict BYOF:** Zero proprietary weights, shaders, or DLLs are committed or redistributed. All packs (`.hxbin`, `.f4bin`, `.pack`) are generated locally by the user from files they own (`NODLL=1`).
> - **GPL-3.0 & upstream cleanliness:** Preserve GPL-3.0 headers and keep upstream ViceFX files cleanly separated where possible.
> - **32 MiB early module region budget:** Maintain `> 6 MiB` free headroom in `check_hx_region.py` (currently **`7,008 KiB` free**) so the module loads cleanly inside `reghook`'s pre-allocated region on Base PS5.
> - **Zero `.bss` overlap with VI-Patch 1.9.5:** Never write into VI-Patch fixed eboot `.bss` slots (`0xE7C5500..0xE7C56D0`, `0xE7C6B00..0xE7C6C10`, `0xE7C7200..0xE7C7C18`, `0xE7C7F00`, `0xE7C7F80`) and Custom radio (`0xE7C6000..0xE7C6B00`, `0xE7C6CC0..0xE7C6F60`, `0xE7C7180..0xE7C71C0`); the full list is VI-Patch's `caves.map`, checked by `user_patches_test.c`.
> - **`v1.4.8` → `v1.4.9` Scope Cut (Hard Requirement):** **`v1.4.8`** is the **last release line** carrying non-core ViceFX extras (Trainer, World/Look, Weather, Look/Script ticks, etc.). Starting at **`v1.4.9`**, HelixFX becomes a **pure Upscalers + Frame Generation** payload only (all Trainer/World/extra hooks and tabs removed) ahead of the **`v1.5`** Native In-Game Settings Menu (`-24 MiB` VRAM).

---

## Release Overview

| Release | Focus | Headline Deliverables |
|---|---|---|
| **`v1.2` / `v1.2.1`** *(shipped)* | **Zero `.bss` Conflicts, Focus FG & `LOCK 60 FG`** | Zero-byte `.bss` overlap with VI-Patch 1.9.5; atomic boot with zero flicker/spurious banners; complete `mvfg_destroy()` reset; Focus FG (`L3+R3`) ON by default; adaptive `LOCK 60 FG` MOTION (`×2`-only, auto-FSR3 on `×3`/other modes). |
| **`v1.3.0`** *(shipped)* | **Focus Fix, `LOCK 60 FG` Stride, MOTION/UI-Mask Polish & Pro Pool** | Per-frame FX class ring (`fx_class.h`, Focus `L3+R3` verified clean on PS5 + descriptor `ps5vk_flush_cpu_cache` + seqlocked reads); `LOCK 60 FG` `l60_pace.h` (`t=0.5f` even stride, E1–E6); `pan_fix` (FGNG bits 2+8), Large Minimap `1.38×`, 40 ms UI-mask cadence/stale guard (`ON/OFF/DEBUG`), `CLEAN MOTION` + `lock60-fg` preset fix, upstream `PASS 9` Guard (`58cd1a0`) & `heap_pool.h` Pro slice (`6dac77d`). |
| **`v1.3.1`** *(built)* | **Overwritten-MV Guard + Live Side-by-Side `MOTION-X`** | Restored PASS 0 `MVC_TAG` overwritten-MV/depth detector (ordered pre-clear, zero-race atomicAdd, resolution-scaled `0.111%` threshold, both A & B slots protected in PASS 6/10) for post-TAA Adrenaline/bleeding/stamina passes; added live side-by-side **`MOTION-X`** (`GEN_XRS=3`, `0 B` extra VRAM, live A/B beside `MOTION` in `LOCK 60 FG`) with FGNG `hold_fix 9`, localized car-shell depth guard (`C1`), and localized emissive taillight/brake-lamp guard; added ES teardown drain (`es_live_stop`/`es_live_gpu_done`) and LSFG `LOCK 60 FG` history preservation (`f4t_lsfg_block(..., skip_gen)`). |
| **`v1.3.2` – `v1.3.4`** *(shipped & verified on Base PS5)* | **Memory/Heap Fixes, Model K `R16F`, 4K Boot Fix, `TAA SKIP` Default & Oberon Phase 1** | Enabled `VK_FORMAT_R16_SFLOAT` storage (`-56/-127 MiB` on Model K), fixed `heap.cpp` spare chunks/rollbacks, 4K boot fragmentation (`f4q_4k_hold`), `uimask` skip telemetry, `rstat` split, `Game TAA = SKIP` default (`-3.2 ms`), `PASS 6` Vulkan specialization + static fast path (`-42%` resolve on Base PS5, `gfg 3.66 ms`), and `PASS 12` Oberon batched reads (`9.5×` faster on BC-250 GFX1013). |
| **`v1.4.0`** *(shipped & verified)* | **DEFLATE SPIR-V (`+912 KiB`), Oberon Phase 2, `HXLSFG01` `.pack` BYOF, Live Switch, `sw_cache` & Model K 4K** | Per-pass DEFLATE SPIR-V (`+912 KiB` early-region headroom); BC-250 Oberon verified `PASS 8` Guard (`-39–40%`), `PASS 11` `32x8` (`-39–45%`), and `FSR3` resolve specialization (`-16–24%`); offline `HXLSFG01` `.pack` BYOF + `f4sc_scope` LSFG shader cache + `F4FG_LIVE_SWITCHING` (F4e drain); 512-entry O(1) `sw_cache.h`. |
| **`v1.4.1`** *(shipped & verified)* | **`HELIXSR K HYBRID` (`236 MiB`), Model K `--ro-weights` (`-5.58%`) & `-16 MiB` Exposure Shrink** | Dedicated `HELIXSR K HYBRID` (`720p→1440p + EASU→4K`, `41.0 → 60.5 fps`, `327 MiB` free), `--ro-weights` binding 14 (`GLK_INV`, `-5.58%` bit-exact), `410 MiB` Native Model K 4K + FG live (`34.2 → 59.5 fps`), Rockstar native 5-tap Catmull-Rom identification, and clean-room `native/one/hxtab_build.h`. |
| **`v1.4.2`** *(shipped & verified)* | **`LSFG 3.1` (`1.71 ms`, `+95 MiB` VRAM), Separate `LSFG 4.0` Entry & `LS1` Hybrid Finish (`+0.22 ms`)** | Fixed warm-cache LSFG heap/pool (`40 MiB` bounded `VmaPool`, `1.68–1.74 ms` GPU, `422.6 MiB` free), separate `LSFG 3.1` & `LSFG 4.0` (`8.1 MiB` aliased) Generator menu entries, and opt-in `LS1` Performance BYOF Hybrid finish (`+3.45 dB` PSNR-Y, `+0.22 ms` on Base PS5). |
| **`v1.4.3`** *(shipped & verified)* | **`LSFG 4.0` `301 → 72` Barrier Compaction (`-43%` GPU!) & Live `Hybrid finish` Row** | Cut `LSFG 4.0` barriers `301 → 72` (`-4,351` PM4 words; `4K 25%`: `6.39 → 3.61 ms`, `4K 33%`: `4.20 ms` on Base PS5); live `Hybrid finish` menu row (`Catmull-Rom` `5.12 ms`, `Lanczos2-AR` `5.63 ms`, `EASU` `5.65 ms`, `Jinc2-AR` `5.90 ms`, `LS1` `5.98 ms`, `0.0 MiB` leak across switches). |
| **`v1.4.3b`** *(in progress)* | **Rockstar Native Clarity, Fast A/B Switching, Crash/OOM & `LS1` Halo Fixes** | Rename `UPS_OFF` → `ROCKSTAR NATIVE` (`NATIVE` in stats bar, light-cyan ON, `1440p TAA + Catmull-Rom` help), honest `NEEDS LSFG` FG hint on 1440p native (live-verified `LSFG 3.1` `33.1→59.3 fps`, `1.67 ms`), gate `Hybrid finish` to `HELIXSR K HYBRID` (`HYBRID K OFF`), fast A/B (`60 s` warm hold, `R1` live compare, 1-reset return, `0.6 s` Upscaler debounce), plus fixes from the `v1.4.3` crash/OOM & `LS1` halo forensic audit. |
| **`v1.4.4` – `v1.4.8`** *(RC1 qualified on Base PS5)* | **Final Upscaler & FG Polish (Last Line with Trainer / World / Extras)** | E FAST, K Hybrid finishes, dark-spot fix and live 1440p FG. **`v1.4.8` is the final release line carrying Trainer, World/Look, and non-core ViceFX features.** |
| **`v1.4.9`** *(hard milestone)* | **Pure Upscalers + Frame Generation Only (Strip Trainer, World & Extras)** | Remove Trainer, World/Look, Weather, Script/Look ticks, and all non-core ViceFX hooks/tabs. Keep **ONLY Frame Generation + Upscalers** — leaner ELF, lower RAM/heap usage, zero extra eboot hooks, and a clean base for `v1.5`. |
| **`v1.5`** *(re-prioritized, after `v1.4.9`)* | **Native GTA VI `HelixFX` Settings Tab (Upscaling + FG) & Overlay Removal (`+24 MiB` VRAM)** | Built directly on top of the `v1.4.9` Upscalers+FG-only runtime: inject a clean native `HelixFX` Settings tab (Upscaling + Frame Gen rows only) into GTA VI's Settings menu with chained `GX_SITE` text lookup (100% coexistence with VI-Patch 1.9.5, `0 B` `.bss` overlap) and retire the `24 MiB` overlay canvas (`MENU_MEM_BYTES`), returning `+22–24 MiB` direct memory directly to Base PS5. |
| **`v1.6` – `v2.0`** | **Native Menu Polish, VRR Pacer & Major Release** | Full coexistence matrix (`VI-Patch × XML × HelixFX`), pause-menu live F4e transitions, VRR Pacer, and reproducible `v2.0` release. |

> **Sequencing note:** `HX-130` (`v1.3`) and `HX-140` (`v1.4`) are self-contained and can be swapped if we decide to ship Lossless `.pack` BYOF first (taking `heap.cpp` `6e95586` alongside `HX-140`). Running `HX-130` first is recommended because it closes all MOTION/`LOCK 60 FG` polish while fresh and lands the `heap.cpp` memory-reclaim prerequisite before live `.pack` switching relies on it.

---

## `v1.2` / `v1.2.1` — Critical Stability, Zero `.bss` Conflicts, Focus FG & `LOCK 60 FG` *(shipped & hardware-verified on PS5)*

### 1. `v1.2.1` — Focus FrameGen (`L3+R3`) & Adaptive `LOCK 60 FG` MOTION *(hardware-verified on Base PS5)*

- **Focus FrameGen ON by default (`f4q-focus-fg`):** `g_f4q_focus_fg` defaults to `true` (opt-out via `/data/ps5-fg-f4q-focus-fg-off`) so Frame Generation stays running smoothly through GTA VI Focus (`L3+R3` / `focus-mid`), paired with `UL_FX_GLOBAL = MV_PUB_ADDR + 0x90` (`0xE7C5790`) + dedicated-memory `fx own` (zero yellow/purple artifacts).
- **Adaptive `LOCK 60 FG` mode (`MODE_LOCK60_FG`, `/data/ps5-fg-lock60-fg`):** Uncaps real rendering up to 60 fps (`GT_STEP_PATCHED`) and paces MOTION using a per-frame 60 Hz phase accumulator (`l60_gen ∈ {0, 1}`, exact fractional `t ∈ [0.20, 0.80]`), locking display output to **60.00 Hz** on both 60 Hz and 120 Hz screens with zero extra VRAM (verified live on Base PS5 with Model K `720p → 1440p`: **`39.90 real → 59.37–60 fps total`** at `59.94 Hz`, `gfg=4.80 ms`).
- **Strict MOTION / FSR3 gating:** MOTION is strictly `×2`-only and exclusively selectable in **`LOCK 60 FG`**; leaving `LOCK 60 FG` or picking `×3`/`×4` automatically switches Generator to **FSR3**.

### 2. Bug C — Zero `.bss` Overlap with VI-Patch 1.9.5

Historical layout only. The original audit omitted Custom radio and understated the stage size. See the README for the current layout.

In `v1.1.0`, three HelixFX/ViceFX data structures in the eboot `.bss` tail (`0xE7C54E8 .. 0xE7C8000`) overlapped VI-Patch 1.9.5's fixed memory slots:

| Region / Structure | `v1.1.0` Range | `v1.2.1` Range | Size | VI-Patch 1.9.5 Conflict |
|---|---|---|---|---|
| `MV_PUB_ADDR` / `VA_PUB` (`mv_pub` + `UL_FX_GLOBAL` at `+0x90`) | `0xE7C5500 .. 0xE7C55D8` | **`0xE7C5700 .. 0xE7C57D8`** (`UL_FX_GLOBAL` = `0xE7C5790`) | `0xD8` (216 B) | **Was colliding** with VI-Patch state (`0xE7C5500..0xE7C5518`) → **0 B overlap** (48 B guard above `0xE7C56D0`) |
| `VA_ALLOC_DATA` (`alloc_shared`) | `0xE7C7000 .. 0xE7C7258` | **`0xE7C5800 .. 0xE7C5A58`** | `0x258` (600 B) | **Was colliding** with VI-Patch `ctx` (`0xE7C7200..0xE7C72C0`) → **0 B overlap** (`1,448 B` free before `0xE7C6000`) |
| `VA_REG_DATA` (`reg_shared` write) | `0xE7C6000 .. 0xE7C7368` (`0x1368` B) | **`0xE7C6000 .. 0xE7C6B00`** (`REG_H2_END` = `0xB00` B) | `0xB00` (2,816 B) | **Was clobbering** Gyro Aim (`0xE7C6B00..0xE7C6C10`), VI-Patch `ctx` (`0xE7C7200..0xE7C72C0`), and `rowtab[0..1]` (`0xE7C72C0..0xE7C7368`) → **0 B overlap** |
| `STAGE_VA_SHARED` (`stage_shared`) | `0xE7C6C40 .. 0xE7C6D38` | `0xE7C6C40 .. 0xE7C6D38` (unchanged) | `0xF8` (248 B) | Cleanly between Gyro Aim (`0xE7C6C10`) and VI-Patch `ctx` (`0xE7C7200`) |
| `GPB_SLOT` / `VA_COUNT` | `0xE7C7F10 .. 0xE7C7F20`, `0xE7C7FF8 .. 0xE7C8000` | Unchanged | 16 B, 8 B | Cleanly clear of Weather Fix (`0xE7C7F00..0xE7C7F08`) and FOV live (`0xE7C7F80..0xE7C7F88`) |

> **Note on opt-in upstream features (`patch-seriesx` / `patch-gamegfx-full`):** `SSK_KEYHIT` (`0xE7C7BF0..0xE7C7BF4`) and `SS3_OLD` (`0xE7C7C00..0xE7C7E0F`) are OFF by default and auto-yield via `seriess.inc` (`ss_words_taken()`) whenever an active XML/VI-Patch entry targets `0xE7C7C00+`. All always-on HelixFX `.bss` regions have **0 bytes** of overlap with VI-Patch 1.9.5, and `UP_KEEP[]` in `native/one/user_patches.inc` is narrowed to our exact sub-ranges.

### 3. Bug A & Bug B — Atomic Startup & Complete `mvfg_destroy()` Reset

- `menu_boot_sync()` and `seed_initial_live_state()` run synchronously before `flip_hook` arms (eliminating `live: 1 → 0` boot flicker).
- Startup/resolution banners and the `ps5fg.c` loading toast are strictly gated on actual active/user-triggered state; native `1440p` launch keeps **Render resolution** (`1440P / 1080P / 720P`) visible in all upscalers while `Keep after restart` settles silently.
- `mvfg_destroy()` resets all post-processing and UI-mask tracking globals (`g_fg_post_sets`, `g_fg_post_pre`, `g_fg_uimask_on`, `g_fg_uim_passes`, `g_fg_uim_check_blocks`, `g_fg_uim_good_run/bad_run/fail_run`, `g_fg_uim_confirmed`, `g_fg_uim_distrust`, `g_fg_uim_rec`, `g_fg_uim_have`, `g_fg_uim_use`) cleanly on live `FG ON → OFF → ON` cycles.

### 4. Known Bugs (`v1.2.1`)

- **Heavy screen-space "filter" effects under Frame Gen (`L3+R3` Focus, heavy damage, Adrenaline):** Much reduced compared to earlier builds, but visual corruption/artifacts still appear intermittently when heavy full-screen post-process filter effects activate or stack during intense fighting or fast driving. Likely caused by transient post-process filter passes/targets around `focus-mid` / `fx own` or non-MV screen-space overlays colliding with the FG splice. *(Workaround for Focus specifically: `/data/ps5-fg-f4q-focus-fg-off`; tracked for `v1.3` investigation.)*
- **Uneven frame pacing / trailing on car lights & fast movement (`LOCK 60 FG`):** Overall framerate and fluidity are smooth, but during fast movement generated frames can occasionally appear late or from slightly before (noticeable on bright fast-moving car lights). Two compounding causes identified in `loop_label_inline.inc`: (1) in `LOCK 60 FG` (`~35–42` real fps → `60 Hz`), real-only frames (`l60_g=0`) stay at un-resampled `t=1.0` (`+25–28 ms` motion jump in one `16.67 ms` vblank) while the next generated frame (`l60_g=1`) can land at `t=0.20–0.33` (`+5.6–8.3 ms` step), creating uneven motion strides that make fast objects appear to hesitate/lag; (2) emissive/bloom light coronas lack matching object motion vectors. *(Tracked for `v1.3` MOTION/`LOCK 60 FG` `t`-smoothing & `pan_fix`, and `v1.5` VRR Pacer.)*

---

## `v1.3.0` — Focus Fix, `LOCK 60 FG` Even Stride, MOTION/UI-Mask Polish & Pro Pool *(shipped & hardware-tested on PS5)*

- **Bug 1 Fix (Heavy Filter Effects — Focus `L3+R3`, Damage, Adrenaline):**
  - **Per-frame FX class ring (`native/m3b3/fx_class.h`, `fsr4/fsr4_f4.inc`, `loop_label_inline.inc`):** `f4_apply_after()` records exact per-frame upscaler outcomes (`PLAIN / MID / HELD / NOBLOCK / RESET / FXCHG`) for `g_es_next_frame`; `flip_hook` routes `HELD`, `NOBLOCK`, class transitions, `RESET`, and `FXCHG ±1` to `skip_gen` (`bgens=0`) with **zero FG restart and zero history wipe** (steady Focus `MID` still runs FG smoothly; `/data/ps5-fg-fx-fg-safe` skips `MID` too).
  - **Descriptor cache coherence + seqlocked reads (`mvview.inc`, `upscale_live.inc`):** Added `ps5vk_flush_cpu_cache((void*)a, 32)` on every rewritten 32-byte GPU descriptor, fail-closed `g_mv_seq` seqlocked `mv_in_read()` replacing raw `.bss` reads, and ~2 Hz active recheck on the worker.
- **Bug 2 Fix (`LOCK 60 FG` Uneven Stride / Car-Light Lag — `native/m3b3/l60_pace.h`, `loop_label_inline.inc`, `mvfg.inc`):**
  - Switched `LOCK 60 FG` generated frames to **`t = 0.5f`** (raising min motion step from `0.25–0.33` → `0.62–0.91` slots and flipping `mvfg.comp`'s `pc.t < 0.5 ? A : B` fallbacks off previous frame `A` at zero GPU cost; `/data/ps5-fg-l60-phase-t` A/B opt-out).
  - Fixed edge cases E1 (`l60_slot_ticks()` independent of `g_hold2`), E2 (`l60_skip` independent of `diet` + `g_fg_nomotion`-safe), E3 (`late_drop` atomic debt feedback), E4 (`l60_starved` FIFO counter), and E6 (explicit per-block `t_override`).
- **MOTION & UI-Mask Polish (`mvfg.comp`, `mvfg_spv.h`, `mvfg_spv_f4i.h`, `mvfg.inc`, `menu.inc`, `menu_draw.h`, `settings.inc`):**
  - **40 ms UI-Mask cadence & stale-mask guard:** Dynamic `mask_newest()` max age (`pc.stale` bits `9..10`) + fallback disabled across `CUT`, `STALE`, and `g_fg_uim_relocate` (`pc.stale & 11u`); standardized labels to **`ON / OFF / DEBUG`** (+ `uimask=debug` preset alias).
  - **`pan_fix` + upstream `PASS 9` Character Guard fix:** FGNG default bits `2+8` (`pc.stale` bit 11, opt-out `/data/ps5-fg-nopanfix`) + `58cd1a0` near-wall Guard fix.
  - **Large Minimap protection:** `PASS 7` `1.38×` bottom-left expanded minimap detection (`HUD_MAP_LARGE`) + `on_minimap_ex()`.
  - **`CLEAN MOTION` preset & `lock60-fg` persistence fix:** Expanded `MP_MAXNAMES` `5 → 6` (`"lock60-fg"`), added built-in **`CLEAN MOTION`** (`MP_BUILTIN = 4`), and normalized preset application to respect MOTION-in-`LOCK 60 FG`-only gating.
- **Upstream PS5 Pro pool slice (`native/m3b3/heap_pool.h`, `lsfg_test.cpp`):** Cherry-picked `6dac77d` (`m3_heap_pool_slice`, 224 MiB Pro slice, Base PS5 unchanged). *(Remaining `6e95586` `heap.cpp` spare-chunk logic queued right before `v1.4` live `.pack` switching.)*

**Hardware verification (`v1.3.0`, Base PS5 `CFI-1014A`, `PID 313`, `1bd5e090`):**
- **Verified working:** Focus (`L3+R3`) now runs cleanly under Frame Gen; `nullfs` self-mount + VI-Patch coexistence clean; `LOCK 60 FG` smooth (especially at high base FPS such as Model E `720p→1440p` generating ~10 fps to reach 60); `26,512 KiB` mapped / **`6,256 KiB` free**, `NODLL_CHECK: 0`, all host test suites PASS.
- **Known issues carried into `v1.3.1`:**
  1. **Non-Focus screen effects (Adrenaline, bleeding/damage, low stamina):** Still exhibit visual artifacts under MOTION Frame Gen (unlike Focus `L3+R3`, which is now clean).
  2. **Rear-car shadows & rear/bottom car lights under heavy FG ratio:** Still glitch when many frames are generated (noticeable under Model K `720p→1440p` ~40→60; much reduced under Model E ~50→60; absent on LPZ Framegen + Lossless). Tracked for `v1.3.1` MOTION audit + side-by-side **LPZ `XRS` (GPL-3.0)** / **Lossless `.pack`** A/B support.

---

## `v1.3.1` — Post-TAA MV-Corruption Guard & Live Side-by-Side `MOTION-X` *(built & Astra-audited, awaiting PS5 hardware test)*

- **Root-Cause Findings (Claude + Astra deep audits):**
  1. **Why Focus (`L3+R3`) was clean while Adrenaline / bleeding / low-stamina still glitched:** Focus had three dedicated protections (`fx-lifetime`, `in[13..18]` repoint, `fx_class.h`), whereas Adrenaline, bleeding, and low-stamina are post-TAA screen-space passes whose transient targets can overwrite `motion_tex`/`depth_tex` after TAA. MOTION's `PASS 0` had lost its `MVC_TAG` (`224..226`) overwritten-MV detector (only FSR3's `fi_mv_prep.comp` still wrote it), sending corrupted finite vectors straight into dilation/scatter/resolve.
  2. **Why rear-car shadows & rear/bottom car lights glitched at high FG ratio (`Model K ~40→60`):** Near road below the bumper won reversed-Z scatter onto taillights/bumper; the only rescues (`fill_fix (3)`, `r17b/r18`) were colour-stillness gates that bright/pulsing brake lamps failed, and `rule 8` then chose dark road closer to unwarped `nr` over the displaced bright lamp.
  3. **Why full LPZ `XRS` cannot be embedded in `v1.3.1`:** Compiling all 43 `source/xrs/shaders/*.comp` with `glslangValidator 16.2.0` + `spirv-opt -Os` showed even the minimal 14-pass tagged subset is **`860 KiB` SPIR-V** (vs `< 112 KiB` net headroom above our `6,144 KiB` early-region floor), requires 5 SSBOs / 256–1024 workgroups / 20 KiB shared memory / `~77–91 MiB` VRAM, and still relies on Lossless for driving in LPZ's own combo mode. Full disk-loaded **Lossless `HXLSFG01` `.pack` BYOF** (first) and **disk-loaded GPL `XRS` pack** (second) are therefore staged for **`v1.4`** sharing `g_f4fg_pool` via `F4FG_LIVE_SWITCHING`.
- **Implemented & Astra-Audited in `v1.3.1`:**
  - **Restored `MVC_TAG` overwritten-MV/depth guard (`mvfg.comp` PASS 0 / 6 / 10, `mvfg.inc`):** Ordered 1-workgroup pre-clear (`pc.stale` bit 13) before each PASS 0 snapshot eliminates stale counters across frame skips without aliasing frame A; race-free unconditional `atomicAdd`; sky `(-10000,-10000)` and outdoor NaN excluded (matching `fi_mv_prep.comp`); resolution-scaled `0.111%` threshold (`(rw*rh)/14400`, `64` at 720p / `144` at 1080p / `256` at 1440p) checked strictly after missing-frame B fallback for both A and B slots.
  - **Side-by-side **`MOTION-X`** (`GEN_XRS = 3`, `/data/ps5-fg-xrs`, preset `motion-x`, `pc.stale` bit 12):** Live A/B toggle beside standard **`MOTION`** inside `LOCK 60 FG` with **0 extra VRAM, 0 raw views, and 0 restart** (`MOTION` stays unmodified as the clean control!). Enables:
    * **FGNG `hold_fix 9` (`bits 1 + 8`):** `9 px` interior clamp guard on `r18` round-6 `±8` taps + lone-sample (`r18on`) `2×` stillness hold (`err > 2*still`, `still < 48`).
    * **Localized Car-Shell Depth Guard (`C1`):** In `fill_fix (3)`, keeps still car vectors inside the central-lower chase band (`x ∈ [960, 2880)`, `y ∈ [860, 1960)`) when both A/B depths match `[0.8, 1.25] × carD` even when brake lamps change brightness.
    * **Localized Emissive Lamp Guard (`rule 8`):** Protects chromatic red/amber brake lamps and intense high-contrast light peaks from `rule 8` dark-road override; HDR `rule 2` uses `nr` under `MOTION-X` to avoid unshifted 50/50 double images.
  - **Safety & Pacing Hardening (from Astra read-only audit):**
    * Base/F4 fallback early snapshot remains opt-in (`/data/ps5-fg-earlysnap-taa`) while `es_live_stop()` / `es_live_gpu_done()` / `es_live_resume()` drain `*g_es_marker` and cancel pending `ES_READY` slots during live Frame Gen OFF teardown (zero UAF).
    * `f4t_lsfg_block(..., skip_gen)` keeps LSFG shared optical-flow history hot across ordinary `LOCK 60 FG` pacing skips (preventing 40 fps LSFG starvation) while `fx_skip` still isolates unsafe FX transitions cleanly.

---

## `v1.3.2` — Memory/Leak Fixes, Model K `R16F`, 4K Gate/Menu Fixes, `FSR3` `LOCK 60` & `Game TAA = SKIP` Default *(built & cross-audited by Astra + Claude, awaiting PS5 hardware test)*

- **Memory, Leaks & Model K `R16F` (`driver/ps5vk_image.c`, `tools/helixsr/build_wave32.sh`, `fsr4/helixsr_k_*.inc`, `heap.cpp`, `fsr4_f4.inc`):**
  - Enabled `VK_FORMAT_R16_SFLOAT` storage-image support in `ps5vk_image.c` (verified in linked driver) and switched Model K's 2× history pair (`84/85`) from `RG16F` to `R16F` (`-56 MiB` at 1440p → `~224 MiB`; `-126.6 MiB` at 4K → `~426 MiB`; opt-out `/data/ps5-fg-hxk-rg16f`).
  - Fixed real `heap.cpp` map-failure rollback, unchecked `unmap`/`release` return codes, alignment overflow guards, and ported upstream `6e95586` bounded spare chunks (`da_own_need` / `da_spare_locked`, 4–32 MiB) with lock-free telemetry/queries and spare/held budget return on reclaim (`heap_spare_test.cpp` + 6-thread stress test).
  - Hardened neural/FG/ES teardown with in-order GPU label-progress escape + quarantine on unconfirmed completion, ES in-flight counter, per-tuple memory admission, no silent pool spill, and per-variant retry with 16 MiB/headroom threshold.
- **4K Gate, Resets & Menu (`fsr4_f4.inc`, `upscale_live.inc`, `menu.inc`, `menu_draw.h`, `settings.inc`):**
  - `f4q_poll` now keeps `Render: 1080P` when switching to `Output: 4K` with Frame Gen ON; `f4n_after_fg` & live OFF reopen `Output: 4K`; `ul_switch_mode` skips redundant same-size launch reset (`-0.85 s`); reset-hold uses explicit deadline + stable-size generation.
  - Replaced `"ON: NEEDS 1080P"` with `"SET RENDER 1080P"` (clarifying Output stays 4K), added honest refusal state / `NOT ENOUGH MEMORY` display, and added `BELOW 30 FPS: 60 HZ NOT LOCKED` overlay hint.
- **Frame Gen & Performance (`fsr3.inc`, `loop_label_inline.inc`, `mvfg.comp`, `menu.inc`, `fsr4_f4.inc`):**
  - Added `FSR3` prime-only path on `l60_skip` frames (fixes `FSR3` frame starvation in `LOCK 60 FG` above 30 real fps) and stopped `LOCK 60 FG` from overwriting explicit `LSFG`/`FSR3` picks.
  - Flipped **`Game TAA = SKIP`** to default for all neural upscalers (`-3.15 to -3.29 ms`; opt-out `/data/ps5-fg-fsr4-run-taa`) with bounded 8-call / 1 s TAA warm-up on planned hand-backs.
  - Shared `r18` `bA`/`bB` taps and skipped `PASS 1` second-half clears when `ntimes == 1` (`mvfg_spv.h` & `mvfg_spv_f4i.h`, `PASS 6` = `48,646` words, `6,208 KiB` free in 32 MiB early region, `0 B` VI-Patch `.bss` overlap, `NODLL=1`).

---

## `v1.4` — Lossless `.pack` BYOF (Phase 1) + Live Switch + HDR Settle *(Ticket `HX-140`, est. 5–7 days)*

### 1. Unified `HXLSFG01` Offline SPIR-V `.pack` (Zero On-Console `vkd3d-shader`)

- **Why not LPZ's `lossless.pack` directly:** LPZ packs raw **GFX1030 OpenGNM/PM4 ISA** (incompatible with `ps5vk`/Vulkan).
- **Why not upstream ViceFX `vkd3d-shader` (`6259f00`):** Embedding `third_party/vkd3d-shader` (~94.6k LOC) burns ~1.5–2.5 MiB of the 32 MiB early region and still does not support LSFG 4.0.
- **Unified `HXLSFG01` `.pack` (`/data/ps5-lsfg/lossless.pack`, ~400 KiB):**
  - Our canonical build *already* links `third_party/lsfg-vk/` without `vkd3d-shader`, so replacing PE/RCDATA parsing with `HXLSFG01` SPIR-V loading adds **~0 KiB net** (saves ~10–30 KiB `.text`) to the early region.
  - Binary container mirrors `hx_bundle.h` / `hxk_bundle.h`: 48-byte `HxLsfgPackHeader` (`magic="HXLSFG01"`, `container_ver=1`, `lsfg_api_ver=31` for Steam LS `3.1 / 3.2 / 3.3` [23 compute shaders, IDs `280..302`], `lsfg_api_ver=40` reserved for Phase 2 **LSFG 4.0**, flags, `payload_fnv64`, `source_dll_fnv`) + 16-byte `HxLsfgShaderEntry[]` + 4-byte-aligned validated SPIR-V blobs (`RenumberBindingsInOrder` + `OpEntryPoint GLCompute`).
  - **Offline BYOF packer (`tools/helixsr/pack_lsfg.py` + Control Center button / optional browser WASM):** Runs locally on the user's owned the Lossless Scaling DLL (extracting native SPIR-V on LS `3.1/3.2.x` or running offline DXBC→SPIR-V on LS `3.3`). The v1.4.8 payload reads the generated packs only.

### 2. Live Cross-Generator Switch (`F4FG_LIVE_SWITCHING`) & Base PS5 VRAM Budget

- Extend `f4fg_live_poll()` (`native/m3b3/fsr4/fsr4_f4.inc`) with `F4FG_LIVE_SWITCHING`: displays user-gated `"SWITCHING GENERATOR..."`, runs our verified F4e drain + `mvfg_destroy()` teardown + `lsfg_heap_reclaim()`, and builds the lean LSFG store + loads `lossless.pack`.
- Wire `f4sc_scope` (`fsr4/shader_cache.h`) around `LsfgShaders` pipeline compilation in `fsr4_f4t.inc`: **~2.5–4.0 s** cold first load, **`< 0.5 s`** on warm subsequent switches/reboots.
- Preserve `f4t_slots_take` / `f4t_slots_give` raw-view slot borrowing around LSFG 10-bit HDR blocks.
- Cherry-pick upstream `58cd1a0` **`PASS 14` LSFG fast-turn checker** + `f5_mode_asks_x3()` (`40→120` honest status).

| Active Upscaler (1440p out) | Upscaler Pool | FG Backend | Est. FG Pool + Chain | Est. Free Direct Memory (Base PS5) |
|---|---:|---|---:|---:|
| **Model K (1440p)** | 280 MiB | FG OFF *(v1.2.1 measured)* | 0 MiB | **402 MiB** |
| **Model K (1440p)** | 280 MiB | MOTION diet *(v1.2.1 measured)* | 178 MiB | **224 MiB** |
| **Model K (1440p)** | 280 MiB | **LSFG `.pack` (flow 0.5, lean)** | **~115 MiB** | **~287 MiB** *(+63 MiB vs MOTION)* |
| **Model K (1440p)** | 280 MiB | **LSFG `.pack` (flow 0.5 + Guard/UI-mask)** | **~155 MiB** | **~247 MiB** *(+23 MiB vs MOTION)* |
| **Model E (1440p)** | 160 MiB | **LSFG `.pack` (flow 0.5 + Guard/UI-mask)** | **~155 MiB** | **~367 MiB** |
| **Game TAA** | 0 MiB | **LSFG `.pack` (flow 0.5 + Guard/UI-mask)** | **~155 MiB** | **~527 MiB** |

### 3. HDR Settle Protection

- Add `g_hdr_settled` barrier in `mvfg.inc` / `menu.inc`: after boot or `expand_count` change, require 4 consecutive agreeing format/HDR polls over `≥ 1.5 s` before locking SDR/HDR overlay conversion, banner tinting, and UI-mask self-checks (holding FG in pass-through while settling) to eliminate boot/mode-switch SDR↔HDR flashes.

**Verification gates (`v1.4`):** `lsfg_pack_test.cpp`, `f4t_pick_test.cpp`, `f5_pick_test.cpp`, `lsfgchk_gpu_test.cpp`, `NODLL=1` check, `check_hx_region.py > 6,000 KiB free`, and PS5 live switch `MOTION → Lossless (.pack) → MOTION → FSR3` under Model K `1440p` (`~2.5–4 s` cold, `<0.5 s` warm, `≥ 240 MiB` free, zero leak, clean fast turns & HDR boot).

---

## `v1.5` — VRR Pacer, Loader Web UI (`:8111` + QR), Model K Traces & Evaluation Gate *(est. 1–2 weeks)*

- **VRR-Aware Frame Pacer (`native/m3b3/vrr_pace.h`, `loop_label_inline.inc`, `tests/vrr_pace_test.cpp`):**
  - Pure host-testable pacer module with outlier-clamped EMA real-frame interval estimator, `48–120 Hz` VRR window and LFC boundary protection, and smooth coordination with `LOCK 60 FG` fractional-`t` on 120 Hz VRR displays (`/data/ps5-fg-vrr-pace`).
- **Loader Web UI (port `8111`) + On-Screen QR Code (`native/one/webui.inc`, `native/m3b3/qr_tiny.h`):**
  - **Runs exclusively in the loader / auto-launcher process (`ps5fg_auto.c` / resident `ps5fg.c`), NEVER inside the game process:** survives game restarts, has full `/data` + network access outside the game sandbox, and adds **0 bytes** to the 32 MiB early module region.
  - Single non-blocking `poll()` pthread, `SO_REUSEADDR` on `0.0.0.0:8111` (clear of FTP `2121`, ELF `9021`, debug `744`, klog `9081`, LPZ `7979`), static `< 64 KiB` buffer, switch writes strictly validated via `st_name_ok()` + `!st_not_switch()`.
  - Writes `http://<ip>:8111` to `/data/ps5-fg/webui-url.txt` for `menu.inc` to render as a compact QR code (`qr_tiny.h`, ~1.5 KiB).
- **1.x Stabilization & Expanded Model K Traces:** Night, rain, fast driving, foliage, and HDR captures validating `HXPS5K01` frametime and image stability.
- **Evaluation Gate — LSFG 4.0 & LPZ v2.0 `XRS`:**
  - **LSFG 4.0 (`lsfg_api_ver=40`):** Evaluate porting FGNG / `lsfg-vk` LSFG 4.0 multi-stage compute graph into `lsfg4_chain.cpp` on top of our `HXLSFG01` container, benchmarking VRAM alongside Model K (`280 MiB`) and GPU ms on Base PS5.
  - **LPZ v2.0 `XRS` / `XRS Sync` (2-day time-boxed audit):** `XRS` is an MV+depth GTA VI engine (same class as `MOTION`, ~140–180 MiB) on OpenGNM plus `XRS Sync` (pre-flip input-latency reduction). Must pass a **strict GPL-3.0 / open-source shader audit** (zero closed blobs). Prefer cherry-picking concrete algorithmic wins (e.g., `XRS Sync`-style pre-flip timing into `antilag.inc` or shadow/character heuristics into `mvfg.comp`) over maintaining a 4th redundant MV generator unless open GLSL decisively beats `v1.3` MOTION.

---

## Upstream ViceFX (`v1.0.0` – `v1.1.1`) Cherry-Pick Triage

| Upstream Commit | Feature | Decision | Rationale |
|---|---|---|---|
| `6e95586` (1.0.0 hf3) | `heap.cpp` 64 MiB chunk-leak fix + `heap_spare_test.cpp` | **TAKE (`v1.3`)** | Prevents OOM across live FG / generator switches. |
| `6dac77d` (1.1.0) | PS5 Pro pool fix (`heap_pool.h`) + LSFG Guard/HUD & cut fixes | **TAKE (`v1.3`/`v1.4`)** | Clean, host-tested stability improvements (`heap_pro_pool_test.cpp`). |
| `58cd1a0` (1.1.1) | `PASS 9` near-wall Guard fix, `PASS 14` LSFG fast-turn checker, `f5_mode_asks_x3()` | **TAKE (`v1.3`/`v1.4`)** | High visual quality gain for MOTION Guard and LSFG fast turns; honest `40→120` status. |
| `56f2e93` (1.0.0 auto) | Resident auto-launcher ELF packaging | **PARTIAL (`v1.5`)** | Natural host process for Loader Web UI (`:8111`). |
| `6dac77d` (1.1.0) | `game_build.h` (`GB()`) `01.003.001` indirection | **DEFER** | Upstream did not commit `game_build_0103.h` / `01.003.001` offset tables; defer until we dump/maintain our own table. |
| `6dac77d` (1.1.0) | Embedded 902 KiB Simplified Chinese font (`zh-Hans.bin`) | **SKIP** | Eats ~14% of remaining early-region headroom; keep out unless loaded externally from `/data/`. |
| `6259f00` (1.0.0 hf2) | `third_party/vkd3d-shader` (94.6k LOC) + `/data/viceFx` path move | **HARD SKIP** | Replaced by offline `HXLSFG01` `.pack` BYOF (saves ~1.5–2.5 MiB early region) and preserves existing `/data/` paths. |
| `0a0bd45` / `ea3b2a9` | WINDYFILM / WINDYLIGHTING / DoF bokeh / glossy cars | **SKIP** | Out of scope for HelixFX upscaler/FG focus. |
| `6dac77d` (1.1.0) | `sbxdata.h` sandbox mount | **SKIP** | Already superseded by our verified `native/one/sandbox_mount.inc`. |

---

## `v1.6` – `v1.9` — Native GTA VI Settings Menu (Beta)

- **Hard `.bss` & Hook Safety Contract (non-negotiable):**
  - **0 bytes** written inside VI-Patch 1.9.5 fixed slots (`0xE7C5500..0xE7C56D0`, `0xE7C6B00..0xE7C6C10`, `0xE7C7200..0xE7C7C18`, `0xE7C7F00`, `0xE7C7F80`) and Custom radio (`0xE7C6000..0xE7C6B00`, `0xE7C6CC0..0xE7C6F60`, `0xE7C7180..0xE7C71C0`); the full list is VI-Patch's `caves.map`, checked by `user_patches_test.c`.
  - Keep new menu state in module memory. The former 1,448-byte gap after the loader now holds registration and stage data. See the current README.
  - **Chained `GX_SITE` text-lookup hook:** Save the existing `GX_SITE` target (original game or VI-Patch's stub) and chain-jump on any non-HelixFX string hash so HelixFX and VI-Patch `"Unlock hidden settings"` both show clean labels simultaneously.
  - **Graceful fallback:** If any eboot byte/cave check fails (`vp_room.h`), native tab injection skips cleanly with zero crash while Overlay (`L1+R1+Touchpad`) and Web UI (`:8111`) remain 100% available.
- **Staged Beta Progression:**
  - **`v1.6` (Probe):** Read-only probe of `GT_SITE`, `GX_SITE`, row-dispatch vtable, and `vp_room.h` cave headroom with VI-Patch ON/OFF + automated host `.bss`-overlap regression test.
  - **`v1.7` (Core Toggles):** Register `"HelixFX"` native Settings tab/submenu wired to live Upscaler, Render/Output Res, Frame Gen, Mode, Generator, and UI-Mask toggles.
  - **`v1.8` (Persistence & Matrix):** Unified sync bus (`g_menu_change` + `/data/ps5-fg-*` + `settings.txt`) keeping Native Settings, Overlay, and Web UI in lockstep; verify 2×2×2 matrix `{VI-Patch ON/OFF} × {XML patches ON/OFF} × {patch-gfxtab ON/OFF}` on PS5 Base & Pro.
  - **`v1.9` (RC Polish):** Smooth pause-menu F4e live transitions and full host/hardware regression sweep.

---

## `v2.0` — Major Release

- Production-ready **native GTA VI Settings menu** with zero-conflict VI-Patch / XML coexistence.
- Complete strict-BYOF upscaler & frame-generation stack (**Model E**, **Model K**, **FSR4 Lite/Full**, **MOTION `LOCK 60 FG`**, **FSR3**, **Lossless `.pack` BYOF**, plus any `v1.5`-approved LSFG 4.0 / `XRS Sync` additions), **VRR Pacer**, **HDR settle**, and **Loader Web UI (`:8111`)**.
- Full host test coverage, verified `check_hx_region.py` (`> 6 MiB` free), and reproducible canonical `NODLL=1` build pipeline.
