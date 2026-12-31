# Models and modes

[Documentation index](../README.md#documentation--navigation-index) · [Packs and installation](BYOF-GUIDE.md) · [Game fixes](GAME-SPECIFIC-FIXES.md)

Hold **L1 + R1** and click the touchpad. Under **Upscaling**, Render is the size the game draws, Output is the size delivered to post-processing. A 4K display can show a 1440p output. Frame generation (FG) adds pictures between real frames. It cannot increase the game's simulation rate.

## v1.5 finish choices

These apply to **v1.5.0 (Slim)** and **v1.4.9 (Full)**. [Which release to choose](../README.md#helixfx-v150-and-v149) · [Frame generation](#v15-frame-generation) · [Earlier modes](#which-mode-should-i-pick)

Both modes reconstruct to 1440p before a 4K finish. Clear finish overrides to get the default. The table uses full upscaler times with MOTION on Base PS5 (v1.5-rc1 Slim test build, SDR) and separate 68-pair GPU replay medians at 1850 MHz on BC-250. All rows start at 1080p.

| Mode and finish | Base PS5 ms | BC-250 ms | When to choose it |
|---|---:|---:|---|
| K HYBRID **CR-SHARP** | **5.25** | 5.036 | Default. Stronger text and fence detail. |
| K HYBRID Lanczos2-AR | 5.66 | 5.502 | Lower temporal variation on the night replay. |
| E FAST **Catmull-Rom** | **3.24** | 2.764 | Default. Lower night variation than CR-SHARP. |
| E FAST CR-SHARP | 3.16 | 2.804 | Highest moving-text correlation among E FAST finishes. |
| E FAST Bilinear | 3.16 | 2.739 | Softest, and fastest in replay. Fine lettering loses contrast. |

K CR-SHARP changed GPU time by **−0.41 ms live** and **−0.466 ms in replay**, adding **0 MiB** of finish VRAM. In the BC-250 crop audit, **0 / 25,559,040** RGB channels (25.56 million tested) exceeded the surrounding four texels’ range, versus 3.39% for K Lanczos2-AR. A bounded pixel can still shimmer. The three E FAST finishes are within 0.08 ms live, which is too close to rank. Choose by picture. For E FAST, CR-SHARP raised night frame-to-frame RMS from 0.00280 to 0.00327.

Use one override per family. Switch names below include the full prefix.

| Choice | E FAST | K HYBRID |
|---|---|---|
| CR-SHARP | `/data/ps5-fg-hx-fast-finish-cr-sharp` | Default or `/data/ps5-fg-hxk-finish-cr-sharp` |
| Catmull-Rom | Default | `/data/ps5-fg-hxk-finish-catmull` |
| Bilinear | `/data/ps5-fg-hx-fast-finish-bilinear` | `/data/ps5-fg-hxk-finish-bilinear` |
| Lanczos2-AR | `/data/ps5-fg-hx-fast-finish-lanczos` | `/data/ps5-fg-hxk-finish-lanczos` |

## v1.5 frame generation

Both releases specialize MOTION PASS 6 and the FSR3 SDR and software HDR resolves without adding an FG pool allocation. These live Base PS5 comparisons measure **frame generation** in SDR with the earlier v1.5-rc0 build. The HDR path has not been checked on a console.

| Mode | Control ms | Specialized ms | Change |
|---|---:|---:|---:|
| E FAST 1080p → 4K, MOTION | 3.0431 | 2.9608 | −0.082 ms |
| E FAST 1080p → 4K, FSR3 | 1.4450 | 1.3292 | −0.116 ms |

**These are single-run samples.** Two native AA runs that both used the general FSR3 resolve differed by 0.047 ms, so treat changes of this size as indicative. The MOTION rows come from separate boots. Changes use the unrounded samples.

In the v1.5-rc1 session, MOTION took 3.01 ms with K HYBRID and 2.98 ms with E FAST at 1080p → 4K. At native 1440p it took **4.81 ms**, with a 2.79 ms upscaler.

**The faster FSR3 path has no measurement at native 1440p AA.** It did not activate in either test session, so that check remains incomplete. [Opt-in LSFG protection](GAME-SPECIFIC-FIXES.md#v15-f4w-guard) has a separate memory cost.

## Which mode should I pick?

| Goal | Start here | What to check |
|---|---|---|
| 720p → 4K with the most measured FPS headroom among the tested E paths | E FAST + Catmull-Rom, dark-spot MED | 50.63 real FPS with FG off. Try MOTION x2 for a 60 Hz target. |
| 1080p → 4K with FG | E FAST + Catmull-Rom | 37.21 real FPS with MOTION. Compare direct E on moving signs. |
| 1440p native AA (DLAA) | E, Render and Output both 1440p | Same-size temporal AA. No finish or dark-spot pass. |
| Sharpest still in the [matched 720p → 1440p comparison](SHOWCASE-RESULTS.md) | K | Won all four sharpness regions. Try K HYBRID for 4K. Sharpness alone cannot establish motion quality. |
| No external packs | ROCKSTAR NATIVE or GAME TAA | MOTION, MOTION-X and FSR3 also run without a pack. |

[Upscalers](#1-upscalers) · [Finishes](#2-spatial-finishes) · [Generators](#3-frame-generators) · [Measurements](#4-base-ps5-results)

## 1. Upscalers

The [menu labels](../native/m3b3/menu_draw.h) use shorter names than some release notes. Availability depends on installed packs, size pairs and memory. Check the running mode after changing a setting. All neural paths require files you prepare yourself.

### ROCKSTAR NATIVE

Restores the game's launch render and post-processing with the slot 10 hook removed. Use this to compare the whole presentation, including resolution. **Press R1** on Upscaling to enter the temporary native comparison and press again to return. Allow time for [the reset and reload](GAME-SPECIFIC-FIXES.md#rockstar-native-comparison). [Comparison logic](../native/m3b3/fsr4/ab_compare.h)

### GAME TAA

Uses the game's temporal anti-aliasing with the [live render and output controls](../native/m3b3/upscale_live.inc). Pick this for a same-size baseline. It can upscale when the two sizes differ. A missing neural chain can also leave this picture on screen.

### FSR4-SOLIZ LITE and FSR 4.1.2 Full

**FSR4-SOLIZ** is the smaller student network (FSR4 Lite). Pick it to reduce neural work. **FSR4** is the full teacher (FSR4 Full), described as FP16 in menu help. Both use the [F4 runtime](../native/m3b3/fsr4/fsr4_f4.inc). The F8 filename alone does not establish FP8 or INT8 arithmetic. The matched still test covers Full only. Full resolved finer detail than TAA but looked softer than E and K.

### HELIXSR E

The [Model E CNN](../native/m3b3/fsr4/helixsr_f4.inc) reconstructs directly at the requested output using motion, jitter and prior frames. Supply the Wave32 + NT16 pack for the exact render **and final output**. For 1080p → 4K choose the 1920×1080 → 3840×2160 pair. [E pack loader](../native/m3b3/fsr4/helixsr_byof.inc)

### HELIXSR E FAST

Added in v1.4.8. Install the same E network for your render size **ending in 2560×1440**, even on a 4K TV. [FAST](../native/m3b3/fsr4/hx_fast.inc) runs every neural pass at that profile. At 4K it writes a 1440p RGBA16F image and [finishes it spatially](../native/m3b3/fsr4/hx_finish.inc). At 1440p the output is already complete, so the grey **1440P to 4K** row remembers your choice.

Smaller output grids reduce neural work and storage. At 1080p → 4K with MED and FG off, the Base PS5 saving was **4.53 − 3.14 = 1.39 ms**. The [port notes](helixsr/README.md) report **98 MiB** saved on BC-250 at **1440p input**. A corresponding Base PS5 memory delta is unverified.

The finish sees only the current 1440p image. A scrolling sign or a strip of background newly revealed behind a car can lose strokes or shimmer if the intermediate missed detail. Direct E can reconstruct those pixels on the finer grid. This is a reason to compare in motion, not a measured error rate. HUD text drawn later follows the game's own path.

### Prism5 FSR 3.1.6

Optional in v1.5.0 and v1.4.9, and off by default. It runs the FSR 3.1.6 shaders from [Prism5](https://github.com/HSgod/Prism5) by HSgod and contributors, with our FP32 speed changes. **It needs no pack.** There is no menu row for it yet.

1. Set Upscaler to **GAME TAA**. Any other upscaler takes priority.
2. Create `/data/ps5-fg-upscaler-prism5-fsr31`.
3. Turn on **Keep after restart**. Otherwise the next launch clears the switch.

On Base PS5 at 1080p → 4K it took **2.35 ms** at 41.37 real FPS, or **3.01 ms** with RCAS, using a 144 MiB pool. Turning it off returned the whole pool. [Session details and the open memory check](https://github.com/mateusgiordani/helixsr-ps5-showcase/blob/main/RESULTS.md#prism5-fsr-316)

### HELIXSR K

The [Model K Transformer](../native/m3b3/fsr4/helixsr_k_f4.inc) trades more time and history storage for strong fine detail. Use a matching Wave32 pack. Optional `--ro-weights` marks static reads for scalar caching. R16F keeps one half-float channel in each large history image. Direct 720p → 4K is a diagnostic with its own pack and `/data/ps5-fg-hxk-native-4k` at launch. [K loader](../native/m3b3/fsr4/helixsr_k_byof.inc) · [Replay design](helixsr/k-runtime.md)

### HELIXSR K HYBRID

Choose the 720p or 1080p **to 1440p** K pack. The full 1440p Transformer writes an intermediate before the [shared 4K finish](../native/m3b3/fsr4/hx_finish.inc), post-FX and HUD. At 720p input the published K pool budget falls from 410 to 236 MiB. Direct 1080p → 4K K has no registered retail pair here. Hybrid avoids budgeting a full 4K Transformer for that input.

Like FAST it cannot reconstruct new temporal detail above 1440p. Choose it for K's fine structure when the GPU budget allows. In v1.4.8 at 1080p with MOTION and Lanczos2-AR, K HYBRID took 5.71 ms versus FAST's 3.75 ms with MED. The still comparison above used direct models at 1440p.

## 2. Spatial finishes

This table describes v1.4.8. In v1.5.0 and v1.4.9, K HYBRID defaults to CR-SHARP, and CR-SHARP and Bilinear are new. See [v1.5 finish choices](#v15-finish-choices).

Use **1440P to 4K** for E FAST or **Hybrid finish** for K HYBRID. The first four filters share the intermediate, require no extra pack or additional filter pool and can change at the next block. Switches below omit `/data/ps5-fg-`. Use one choice per family. [Menu writes](../native/m3b3/menu.inc) · [Dispatch and fallback](../native/m3b3/fsr4/hx_finish.inc)

| Finish and shader | What to look for | E FAST switch | K HYBRID switch |
|---|---|---|---|
| [CATMULL-ROM](../native/m3b3/fsr4/hxk_catmull_rom.comp) | Fastest cubic option, five bilinear colour taps. Smooth text, possible halos around bright edges. | Default, clear overrides | `hxk-finish-catmull` |
| [LANCZOS2-AR](../native/m3b3/fsr4/hxk_lanczos2_ar.comp) | Two-lobe Lanczos with anti-ringing. Sharper lettering than EASU, less clean around lights. | `hx-fast-finish-lanczos` | v1.4.8 default, `hxk-finish-lanczos` |
| [JINC2-AR](../native/m3b3/fsr4/hxk_jinc2_ar.comp) | Circular radial filter with anti-ringing. Low peak ringing at higher cost than Catmull-Rom. | `hx-fast-finish-jinc` | `hxk-finish-jinc` |
| [EASU](../native/m3b3/fsr4/hxk_easu_4k.comp) | AMD FSR 1 edge-adaptive scaling. Clean bright lights, softer text. | `hx-fast-finish-easu` | `hxk-finish-easu` |
| [LS1 Performance](../native/m3b3/fsr4/hxk_ls1_pre.comp) | Lossless Scaling detail on fences and text. Extra GPU work, 42.2 MiB and a reload. | `hx-fast-ls1` | `hxk-ls1` |

LS1 needs your own LS1 pack. If missing or refused, FAST uses **Catmull-Rom** and Hybrid uses **EASU**. The [shared sharpness control](../native/m3b3/fsr4/hx_finish.inc) reads `hxk-ls1-sharp0` through `hxk-ls1-sharp4` (middle by default). These are switches, separate from RCAS. [LS1 output conversion](../native/m3b3/fsr4/hxk_ls1_post.comp)

## 3. Frame generators

**One generator per session (F4W).** The [startup selector](../native/m3b3/fsr4/fsr4_f4s.inc) reserves resources for one backend so other generators leave space for the game and upscaler. Pick a different backend, close the game and relaunch. The menu can show a pending pick while the old generator runs. MOTION and MOTION-X share resources and can switch live in LOCK 60 FG x2.

| Generator | Input and controls | Main compromise |
|---|---|---|
| [MOTION](../native/m3b3/mvfg.inc) | Built-in game vectors and depth, 1440p and 4K output | HUD rules and SDR silhouette protection. Snapshot reduction above 1080p sacrifices vector resolution. |
| [MOTION-X](../native/m3b3/mvfg.comp) | Same backend plus hold 9, car depth and emissive taillight rules (`xrs`) | More conservative vehicle edges can hold real pixels. No additional pool. |
| [FSR3](../native/m3b3/fsr3.inc) | Built-in AMD FSR 3.1 optical flow and frame interpolation, 1440p live prep and 4K output | Separate backend with its own [resolve](../native/m3b3/fsr3/fi_resolve.comp). Requires full live inputs at 1440p. [Design](fsr3.md) |
| [LSFG 3.1](../native/m3b3/fsr4/lsfg_byof.inc) | Your LSFG 3.1 pack, ABI v1, Performance optical flow | Lower flow resolution saves work but can miss small moving details. |
| [LSFG 4.0](../native/m3b3/fsr4/lsfg4_chain.inc) | Your LSFG 4.0 pack, ABI v2 graph, midpoint generation | Compacts redundant GPU waits. Higher flow scale costs time and scratch space. |

**MOTION-X in motion.** The [resolve rules](../native/m3b3/mvfg.comp) gate shadow holds by proximity, test the car's depth shell and protect bright lamps. In the HDR fallback for rule 2, X selects the nearer real sample where standard MOTION blends unshifted samples. This can reduce a double image but make the transition less smooth. Leaving LOCK 60 FG or choosing x3/x4 changes the menu selection to FSR3, subject to session admission.

Both LSFG packs go in `/data/ps5-lsfg/`. Unless you turn on the [optional Guard](GAME-SPECIFIC-FIXES.md#v15-f4w-guard), the [F4W LSFG path](../native/m3b3/fsr4/fsr4_f4t.inc) omits MOTION's external mask and character passes. A detected UI layer does not guarantee a stable phone or silhouette. See [which guards run](GAME-SPECIFIC-FIXES.md#hud-and-character-protection).

## 4. Base PS5 results

[v1.4.8 samples](helixsr/README.md) · GTA VI, CFI-1014A, FW 11.40, 12,438 MiB direct memory, stock graphics throughout. Three boots, zero crashes or block build failures observed. Selected averages below time **only the upscaler**. FPS counts real frames. Each row is a sample in the tested scene.

| Render → Output | Active FG | Mode | Dark-spot | GPU ms | Real FPS |
|---|---|---|---|---:|---:|
| 720p → 4K | Off | E / FAST Catmull-Rom | MED | 4.37 / 2.60 | 46.67 / 50.63 |
| 1080p → 4K | Off | E / FAST Catmull-Rom | MED | 4.53 / 3.14 | 38.32 / 40.62 |
| 1440p → 4K | Off | E / FAST Catmull-Rom | Bypass | 4.61 / 3.04 | 30.81 / 32.47 |
| 1080p → 4K | MOTION | FAST Catmull-Rom / Lanczos2-AR / LS1 | MED | 3.21 / 3.75 / 3.85 | 37.21 / 36.54 / 35.97 |
| 1080p → 4K | MOTION | K HYBRID Lanczos2-AR / LS1 | — | 5.71 / 5.98 | 32.96 / 32.65 |
| 1080p → 4K | LSFG 3.1 | FAST Catmull-Rom | MED | 3.26 | 38.85 |
| 1440p → 1440p | MOTION / FSR3 | E | Bypass | 2.69 / 2.71 | 30.63 / 32.51 |

MOTION retained its 178 MiB FG pool at 1440p. FSR3 ran on a separate boot. The LSFG boot's LS1 request lacked a confirmed rebuild. No LS1 timing is inferred from it.

**Separate [frozen pier capture](SHOWCASE-RESULTS.md)** at 720p → 1440p, FG, RCAS and grading off. Chain usage is within a 320 MiB pool. These values cannot be added to later pool budgets as if measured together.

| Mode | Average GPU ms | Real FPS | Chain MiB |
|---|---:|---:|---:|
| GAME TAA | — | 47.27 | 0 |
| E | 2.03 | 46.96 | 142.5 |
| FSR4 Full | 4.12 | 46.53 | 149.7 |
| K | 5.20 | 43.66 | 263.7 |

For a generator-only example, [v1.4.3](helixsr/README.md) measured LSFG 4.0 at 4K with K HYBRID from 720p. At 25% flow it took 3.61 ms with a 12 MiB graph pool. At 33% it took 4.16–4.22 ms with 18 MiB. This excludes the rest of the session's allocations. Comparable per-mode figures for every combination are unavailable.

[Back to selector](#which-mode-should-i-pick)
