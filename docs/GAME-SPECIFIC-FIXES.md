# GTA VI fixes on Base PS5

[Documentation index](../README.md#documentation--navigation-index) · [Modes and measurements](MODELS-AND-MODES.md) · [Technical notes](technical.md)

These notes cover the rendering and frame-generation paths of v1.4.8, v1.4.9 and v1.5.0, including the optional [F4W Guard](#v15-f4w-guard), for GTA VI, PPSA38500 01.002.001. Menu labels come from [menu_draw.h](../native/m3b3/menu_draw.h). Switch names below omit `/data/ps5-fg-`. Prefer the [menu](../native/m3b3/menu.inc) when a row exists.

| What you see | Start here |
|---|---|
| Black flecks on roads or foliage at night | [Dark-spot fix](#dark-spot-fix) |
| Ghosting after switching models, soft textures | [Game TAA and texture detail](#game-taa-and-texture-detail) |
| Focus glitches, wavy distance after a reset | [Focus and heat haze](#focus-and-heat-haze) |
| Trails on cuts or bad motion at 1440p | [Motion and exposure](#motion-and-exposure) |
| 4K pending or a temporary pause in FG | [Reset and memory gates](#reset-and-memory-gates) |
| Phone, subtitles, hair or car shadows warp | [HUD and character protection](#hud-and-character-protection) |
| Compare with an unmodified game picture | [Rockstar Native comparison](#rockstar-native-comparison) |
| Overlay memory, VI-Patch, missing packs, display cadence | [Memory and compatibility](#memory-and-compatibility) |

## Dark-spot fix

**Upscaling → Dark-spot fix → MED** is a good starting point for HELIXSR E and E FAST with 720p or 1080p input. Switch live between OFF, LOW, MED and HIGH. Clear the level switches for OFF or use one of `hx-df-low`, `hx-df-med`, `hx-df-high`. A 1440p input bypasses the pass, including native AA and FAST to 4K. K and FSR4 do not use it.

The game can supply transient dark pixels before reconstruction. Model E enlarges them. At grazing angles on ground lit from the side, adjacent holes form long streaks that an isolated-pixel test misses. Foliage also contains real fine dark lines, so lifting every dark pixel would destroy detail.

1. [hx_df.comp](../native/m3b3/fsr4/hx_df.comp) v2.1 checks how evenly device depth changes across a 5×5 patch. A sloping plane can pass even at a steep view angle. Object edges usually fail.
2. On planes, the current pixel must be unusually dark against its own reprojected mean and nearby history, with enough neighbours still lit. This catches clusters while protecting paint and whole-scene lighting changes. Elsewhere a stricter isolation test protects detail. Thin ridges and the two-pixel border are excluded.
3. The planar mean tracks game colour independently of the correction. Neighbours cap the lift. After a limited run of corrections the shader accepts persistent darkness. [hx_df.inc](../native/m3b3/fsr4/hx_df.inc) scales thresholds and limits with the output-to-render ratio of the neural stage. HIGH can soften or briefly hold thin moving shadows. Try LOW or OFF when checking them.

The pass reuses game depth but needs a colour image and two histories. The runtime sizes these at 21.1 MiB for 720p or 47.5 MiB for 1080p. If the larger pool fails, it retries **Model E alone**. Image or descriptor failure also leaves the original input connected. The optional pass adds no mandatory memory to baseline admission. It cannot guarantee the base model fits. OFF can still copy through an allocated pass. Re-enabling restarts only filter history.

At 1080p → 4K with FG off, [MED minus OFF](helixsr/README.md) was +0.02 ms on FAST and +0.11 ms on direct E, including sample variation.

## Game TAA and texture detail

**GAME TAA** as an upscaler enables the [slot 10 hook](../native/m3b3/upscale_live.inc) via `upscaler-taa`. It adjusts render and post scales during the game's reset. Neural modes use that infrastructure too. ROCKSTAR NATIVE releases it once launch sizes return.

**Game TAA → SKIP** controls different work. The [slot 13 apply path](../native/m3b3/fsr4/fsr4_f4.inc) lets the game record its dispatches. After verified neural insertion it replaces eligible TAA dispatches with equal-length no-ops to avoid paying for a picture about to be overwritten. If insertion fails, game TAA remains available. Its history can be stale for several frames, and skipped writes can leave old alpha. **RUN** (`fsr4-run-taa`) spends GPU time to retain those updates.

For soft textures at reduced render size, [automatic LOD bias](../native/m3b3/lod_bias.inc) (`lodbias-auto`) asks the game to recalculate texture sampling from the size ratio. It restores the original mode at equal size. Finer texture levels can shimmer in motion.

## Focus and heat haze

- **L3 + R3 Focus, slow motion and heavy post-FX.** During an effect the normal pass layout can change. [Live effect handling](../native/m3b3/upscale_live.inc) tracks the render-size colour and mask targets and can give the colour image separate storage to avoid reuse at lower sizes. That costs direct memory. `nofxown` leaves ownership with the game.
- **Frame pairing.** [fx_class.h](../native/m3b3/fx_class.h) records plain, split Focus, held or missing blocks per frame. The [flip loop](../native/m3b3/loop_label_inline.inc) can suppress interpolation across transitions, reset frames or incompatible blocks without restarting FG. Steady compatible pairs can resume. Expect fewer generated pictures during transitions.
- **Wavy distant detail after reset.** The game recreates a heat-haze distortion input on reused pages without clearing it. [The reset handler](../native/m3b3/upscale_live.inc) zeros the validated single-level writable target once per recreation. It skips unsafe mappings. `nohazefix` leaves the original contents for comparison.

## Motion and exposure

[The apply hook](../native/m3b3/fsr4/fsr4_f4.inc) reads post-apply jitter in render pixels. It normally negates both axes and zeros invalid or out-of-range components. A camera cut resets temporal reconstruction. E also checks sequence gaps, rebuilds and jitter-mode changes. This avoids carrying an old viewpoint into the new frame at the cost of rebuilding detail.

[Motion snapshot PASS 0](../native/m3b3/mvfg.comp) treats NaN and infinite vectors as sky/no motion so bad coordinates do not propagate. At a 1440p render MOTION and MOTION-X choose the nearest valid reversed-Z sample per 1080p snapshot cell and scale motion by 0.75. Invalid cells become sky. A source-size change marks a cut even if the stored size stays unchanged. This keeps the 178 MiB pool but loses some fine motion. [FSR3](../native/m3b3/fsr3.inc) requires its own live preparation at 1440p. [Pass 11](helixsr/README.md) found 0.0000% nonfinite vectors over 300 sampled frames.

[Exposure logic](../native/m3b3/fsr4/f4_exp.comp) rejects invalid luminance and restarts invalid adaptation state. In [K's allocator](../native/m3b3/fsr4/helixsr_k_f4.inc), the two 1×1 exposure images use **RG16F**. **R16F** saves storage on the much larger history images 84 and 85. The direct K diagnostic `hxk-rg16f` spends more memory there. Hybrid keeps R16F.

## Reset and memory gates

Changing Render, Output or the native comparison while FG still reads old surfaces can invalidate an in-flight frame. The safeguards are automatic.

1. [Live reset handling](../native/m3b3/upscale_live.inc) holds FG before draining the chain. [The frame loop](../native/m3b3/loop_label_inline.inc) and [snapshot logic](../native/m3b3/mvfg.inc) stop new work and wait for presentation, GPU retirement and three real-only flips while the loop runs.
2. [F4 retirement and admission](../native/m3b3/fsr4/fsr4_f4.inc) cancel unsubmitted builds, wait for submitted work, reclaim deferred memory and sample free kernel memory. The 4K reset gate requires 64 MiB free. It can stage a smaller render first or wait. This is separate from the 80 MiB game headroom used in pool admission. A large enough contiguous block must also exist.
3. The render hook posts the reset at a frame boundary. Unexpected display registration changes delay resets. FG waits for 30 stable flips afterward. A stalled drain can abandon an unposted request after 30 seconds. Check the applied sizes before trying again.

A brief TAA picture or real-only interval can be intentional. [Published reset tests and limits](helixsr/README.md) distinguish host stress tests from live samples. Three clean v1.4.8 sessions cannot guarantee every transition.

## v1.5 F4W Guard

**Optional and off by default** in v1.5.0 (Slim) and v1.4.9 (Full). F4W Guard tries to repair the character and opaque, still HUD or phone areas in LSFG 3.1 and 4.0 frames.

- **Turn it on:** create `/data/ps5-fg-f4w-guard` before LSFG is built. Remove it to return to the default on the next build. The `noguard` switch disables protection.
- **Memory:** 0 MiB when off. Building it takes a **64 MiB** pool. In our 1080p → 4K sessions, free memory ended about 128 MiB lower with it on, so leave extra room.
- **Render size:** up to 1920×1080. Larger frames skip the guard until the render fits.

| Base PS5, LSFG 3.1, E FAST 1080p → 4K | LSFG ms | Real FPS | Guarded blocks | Rejected at 1080p |
|---|---:|---:|---:|---:|
| Guard off | 1.71 | 38.38 | – | – |
| Guard on, same session | 3.05 (**+1.34**) | 36.61 | 2,121 | 0 |
| Guard on, separate launch | 3.14 | 36.90 | 1,991 | 0 |

Both guarded sessions started at 1440p. The 94 and 176 blocks rejected there were all larger than 1080p, as designed. These counters show that the guard ran, not that a given pixel was repaired. LSFG 4.0 has not been timed with the guard.

**HUD and phone repair is not proven on a console yet.** The game's exact UI masks stayed off (`uimask=0`) in these sessions. The evidence below comes from synthetic scenes.

| BC-250 test, 1080p → 4K | Result |
|---|---|
| With paired masks | All damaged opaque phone pixels and stationary scrolling-screen bezel pixels were repaired. No translucent text was recovered. The clean night frame was unchanged. |
| Without confirmed pairing | The still opaque phone recovered. The stationary bezel around the scrolling screen remained warped. |

**If the phone bends**, check whether paired masks are valid. A detected UI layer alone is insufficient. The paired path requires opaque pixels in both masks. **Translucent phone text is not restored in this version.** Work on it is planned for v1.5.1. [Finish choices](MODELS-AND-MODES.md#v15-finish-choices) address upscaling detail separately.

## HUD and character protection

The following paths apply with the optional [F4W Guard](#v15-f4w-guard) off.

Use **Tuning → UI masks → DEBUG** to inspect coverage where supported. ON uses the game's UI layer when valid. OFF falls back to HUD rules (DETECT, ALWAYS or SOFT). **Character guard** protects the player separately. **Scene changes → REAL** avoids interpolating across cuts. BLEND can keep cadence at the cost of mixing unrelated frames.

| Active path | What actually runs |
|---|---|
| [MOTION and MOTION-X](../native/m3b3/mvfg.inc) | HUD checks and resolve, exact mask validation and capture when available, then SDR silhouette protection (PASS 8). HDR keeps resolve rules. Neither executes PASS 9. |
| [FSR3](../native/m3b3/fsr3.inc) | Uses mask validation and capture when available with its own [resolve shader](../native/m3b3/fsr3/fi_resolve.comp). |
| [Classic full-resource LSFG 3.1](../native/m3b3/loop_label_inline.inc) | Conditional PASS 9 after recording, requiring valid snapshots, dimensions, backend count and one or two generated frames. SDR and HDR can use the guard. Only HDR schedules the extra mask checks here. |
| [F4W LSFG 3.1](../native/m3b3/fsr4/fsr4_f4t.inc) and [4.0](../native/m3b3/fsr4/lsfg4_chain.inc) | Shared work, generation and copy. No external MOTION snapshot, mask or character passes 0, 7, 8, 9 or 11 in this sequence. Stale-frame and cut checks can suppress presentation. |

**Why the phone can still bend.** [The shader](../native/m3b3/mvfg.comp) uses paired, age-checked UI masks to separate HUD pixels from scene motion. The silhouette guard can restore real-frame pixels inside the player at the cost of less fluid movement. The per-pixel head repair belongs to PASS 9 even though a shared flag mentions it elsewhere. `nouimask`, `uimaskdebug`, `noguard` and `noheadfix` affect only paths that execute the corresponding work. The classic guard leaves HUD pixels as generated. Detecting a phone layer alone cannot repair an already warped phone. The 3.1 session supports the omission. The 4.0 conclusion follows the dispatch code and makes no claim about internal model semantics.

**Road shadows (TEST 5J).** When the road moves under a stationary shadow boundary, warped samples can draw a dark box near a car. [MOTION](../native/m3b3/mvfg.comp) and [FSR3](../native/m3b3/fsr3/fi_resolve.comp) favour the warped sample closer to brightness at the same screen position under the edge test. This can hold a boundary during genuine lighting changes. Use `noshadowedge` to disable it. MOTION-X adds vehicle depth, lamp and hold rules on the same backend.

## Rockstar Native comparison

Press **R1 alone** on Upscaling, release it and look around. Press again to return. The [button test](../native/m3b3/fsr4/ab_compare.h) triggers on a press. Closing the menu keeps the comparison active for up to 120 seconds. Changing Upscaler, Render or Output ends it. [Menu logic](../native/m3b3/menu.inc) refuses a busy transition, capture or an already native selection.

The original selection, preset and switch files survive. Each direction can require a reset and the neural chain reloads on return. For a same-size comparison choose GAME TAA instead.

## Memory and compatibility

- **Banded overlay.** [Menu rendering](../native/m3b3/menu.inc) snapshots rows under the controller lock and draws reusable 128-pixel bands, publishing the completed back picture once. Nine passes trade extra drawing work for **17.25 MiB** scratch instead of 24 MiB, saving **6.75 MiB** before allocator rounding. The [host comparison](../native/m3b3/tests/menu_banded_test.cpp) covered 424 SDR/HDR pictures with zero differences.
- **VI-Patch 1.9.5 and Custom radio.** [HXREG-LAYOUT/2](../native/m2r/reg_layout.h) relocates registration and the first stage into padding ending at the radio boundary. Use matching hook, module and payload builds. The [published address check](helixsr/README.md) found **0 B overlap** between seven ranges and 75 reservations including three radio BSS ranges. It does not establish runtime compatibility with every patch combination.
- **Direct memory.** [Pool selection](../native/m3b3/fsr4/f4o_pick.h) and [single-generator startup](../native/m3b3/fsr4/fsr4_f4s.inc) leave room for the game by avoiding simultaneous generator allocations. A different backend requires relaunch. A refused optional feature can leave a cheaper fallback active.
- **Pack visibility.** [The loader](../native/one/sandbox_mount.inc) uses a temporary nullfs mount to expose the existing `/data` tree inside the game sandbox when needed. This makes packs, caches and switches visible without duplicating them. The payload cleans up its mount on exit. A missing mount can look like missing packs. [Mount lifecycle](helixsr/shadowmount.md)
- **60 and 120 Hz.** [I6 native pacing](../native/m3b3/native_pace.h) lets VideoOut pace eligible real-only frames without an overlay. Hardware supports one to three refresh intervals per flip. At 120 Hz, 30 FPS needs four, so the limiter stays active. `native-off` forces the limiter. [LOCK 60 FG pacing](../native/m3b3/l60_pace.h) separately schedules real and generated frames toward 60 Hz when timing permits.

[Back to modes](MODELS-AND-MODES.md)
