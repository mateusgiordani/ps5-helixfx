# HelixSR Models E and K on PS5 via ViceFX — port documentation

**HelixFX v1.4.9 is the final full release with Trainer, World and Extras** (backporting all v1.5 upscaling, frame-generation, CR-SHARP, F4W Guard, and Prism5 FSR 3.1.6 improvements). **HelixFX v1.5.0** is the new Slim default release focused on upscaling and frame generation.

On Base PS5 (CFI-1014A, 12,438 MiB, FW 11.40), three GTA VI RC1 sessions with stock game graphics recorded zero crashes and zero block build failures. At 1080p to 4K with frame generation off and the dark-spot fix on MED, **HELIXSR E FAST** with Catmull-Rom averaged **3.14 ms** and **40.62 real FPS**. Unchanged direct HELIXSR E averaged **4.53 ms** and **38.32 real FPS**. These are sampled upscaler times and real frame rates in the tested scene.

With frame generation off, Catmull-Rom E FAST to 4K averaged 2.60 ms at 720p (MED), 3.14 ms at 1080p (MED) and 3.04 ms at 1440p (filter bypass). With MOTION at 1080p to 4K, Catmull-Rom, Lanczos2-AR and LS1 averaged 3.21, 3.75 and 3.85 ms respectively. K Hybrid averaged 5.71 ms with default Lanczos2-AR and 5.98 ms with LS1.

- **Dark-spot fix (hx_df v2.1)** switched live through OFF, LOW, MED and HIGH at 720p. At 1080p with FG off, MED minus OFF was +0.02 ms on FAST and +0.11 ms on direct E. These differences include sampling variation.
- **1440p native AA with E** averaged 2.69 ms and 30.63 real FPS with MOTION (0 MiB added to the 178 MiB pool). FSR3 on its own boot averaged 2.71 ms and 32.51 real FPS. Live pass 11 reported 0.0000% NaN/Inf motion vectors over 300 frames.
- **v15a banded menu overlay** uses 17.25 MiB of scratch memory, down 6.75 MiB. The host compared 424 SDR/HDR pictures with zero differences.
- **v146-zero-vip-overlap** uses `HXREG-LAYOUT/2`. The host compared 7 ranges against all 75 VI-Patch 1.9.5 reservations, including three Custom radio BSS ranges, and found 0 B of overlap. This checks addresses only.

### Base PS5 RC1 measurements

GPU columns show upscaler block times. Real FPS comes from the 15-second pacing samples and excludes generated frames. CR means Catmull-Rom, LZ means Lanczos2-AR and DF means dark-spot fix. The finish column records the requested configuration. Rows stay in capture order.

| Boot | Active FG | Render to output | Mode and finish | DF | GPU min (ms) | GPU avg (ms) | Real FPS |
|---|---|---|---|---|---:|---:|---:|
| 1 | MOTION | 1080 to 4K | E | MED | 4.40 | 4.66 | 35.09 |
| 1 | MOTION | 1080 to 4K | E FAST CR | MED | 3.11 | 3.21 | 37.21 |
| 1 | MOTION | 1080 to 4K | E FAST LZ | MED | 3.54 | 3.75 | 36.54 |
| 1 | MOTION | 1080 to 4K | E FAST LS1 | MED | 3.80 | 3.85 | 35.97 |
| 1 | MOTION | 1080 to 4K | E FAST CR | MED | 3.12 | 3.26 | 37.25 |
| 1 | MOTION | 1080 to 4K | E FAST LS1 | MED | 3.80 | 4.03 | 36.11 |
| 1 | MOTION | 1080 to 4K | K HYBRID LZ | N/A | 5.57 | 5.71 | 32.96 |
| 1 | MOTION | 1080 to 4K | K HYBRID LS1 | N/A | 5.85 | 5.98 | 32.65 |
| 1 | MOTION | 1440 to 1440 | E | N/A | 2.61 | 2.69 | 30.63 |
| 1 | MOTION | 1440 to 1440 | E | N/A | 2.62 | 2.84 | 30.65 |
| 1 | Off | 1080 to 4K | E | OFF | 4.27 | 4.42 | 38.59 |
| 1 | Off | 1080 to 4K | E | MED | 4.38 | 4.53 | 38.32 |
| 1 | Off | 1080 to 4K | E FAST CR | OFF | 2.96 | 3.12 | 40.85 |
| 1 | Off | 1080 to 4K | E FAST CR | MED | 3.08 | 3.14 | 40.62 |
| 1 | Off | 1080 to 4K | E FAST LS1 | MED | 3.89 | 3.96 | 39.52 |
| 1 | Off | 720 to 4K | E | MED | 4.23 | 4.37 | 46.67 |
| 1 | Off | 720 to 4K | E FAST CR | OFF | 2.41 | 2.50 | 51.10 |
| 1 | Off | 720 to 4K | E FAST CR | LOW | 2.53 | 2.67 | 50.81 |
| 1 | Off | 720 to 4K | E FAST CR | MED | 2.49 | 2.60 | 50.63 |
| 1 | Off | 720 to 4K | E FAST CR | HIGH | 2.49 | 2.60 | 50.14 |
| 1 | Off | 720 to 4K | E FAST LS1 | MED | 3.25 | 3.37 | 49.20 |
| 1 | Off | 1440 to 4K | E FAST CR | N/A | 2.92 | 3.04 | 32.47 |
| 1 | Off | 1440 to 4K | E | N/A | 4.46 | 4.61 | 30.81 |
| 2 | LSFG 3.1 | 1080 to 4K | E FAST CR | MED | 3.10 | 3.26 | 38.85 |
| 2 | LSFG 3.1 | 1080 to 4K | E FAST LS1* | MED | 3.11 | 3.20 | 38.79 |
| 2 | LSFG 3.1 | 1080 to 4K | E | MED | 4.42 | 4.59 | 36.74 |
| 2 | LSFG 3.1 | 1080 to 4K | K HYBRID LZ | N/A | 5.58 | 5.86 | 28.76 |
| 2 | LSFG 3.1 | 720 to 4K | E FAST CR | MED | 2.50 | 2.58 | 45.80 |
| 3 | FSR3 | 1440 to 1440 | E | N/A | 2.61 | 2.71 | 32.51 |
| 3 | FSR3 | 1080 to 4K | E FAST CR | MED | 3.08 | 3.26 | 34.68 |

Boot 1 stayed on MOTION for all ten FG samples, including requests for LSFG and FSR3. Boots 2 and 3 confirmed those generators separately. The two 1440p MOTION rows are distinct samples.

\* The LSFG boot recorded an LS1 request without a new chain build. Its 3.20 ms sample cannot establish LS1 performance. The 3.85 ms MOTION sample and the 3.96 ms FG-off sample at 1080p confirmed the LS1 finish. The final FSR3 sample includes a render switch and 13 history resets.

[Clair Obscur: Expedition 33 on BC-250](expedition33-bc250.md) compares live stock benchmarks with offline HelixFX Vulkan replay of eight matched UE5 frames. HX-TS MED reduced tree RMS by 15.9% versus replay E. The report includes three lossless sheets and separates GPU throughput from gameplay FPS.

## HelixFX v1.4.8 - live MOTION at 1440p

MOTION and MOTION-X in LOCK 60 FG (x2) accept live 16:9 renders from 256x144 through
2560x1440, including Rockstar Native and 1440p DLAA. Above 1080p, PASS 0 partitions
source texel centres into the 1920x1080 ring. Each cell takes the first valid sample
with maximum reversed-Z depth. At 1440p, signed motion scales by 0.75 before packing.
The sky sentinel remains unchanged. An entirely invalid cell becomes sky at depth zero.
No new GPU allocation is needed. The 178 MiB pool budget is unchanged.

Slots retain both source and effective dimensions. A source change sets CUT and holds
generation across the transition, even when the effective dimensions match. Generation
uses the read slot's effective size. LSFG admission stays independent of optional Guard.
FSR3 uses its own live prep at 1440p and refuses reduced snapshots.

PSSR and Pro TAA snapshot mode remain limited to 1080p. Early copies require matching
motion and depth descriptors at insertion. MOTION also checks both older frames for
insertion before reading history. FSR3's predictive check for the next frame still
requires the GPU tag. Missing or mismatched snapshots never enable late live reads.

Run `native/m3b3/tests/run_motion_1440p_test.sh` and `run_fsr3_prep_partition_test.sh`
with bash. Extended checks of descriptor rotation, rapid motion, edges, cuts and MVC
false positives still need live validation.

## HelixFX v1.4.6 - live FSR3 at 1440p

Live passes 11/21 accept motion and depth views of equal size through 2560x1440.
Above the 1920x1080 MOTION ring, including ROCKSTAR NATIVE, the 960x540
field uses up to three taps per axis with no pool growth. Below 2:1 each
axis keeps its legacy taps.

Early snapshot (passes 17/24):
- Used with Pro PSSR and with the Pro TAA mode (`earlysnap-taa` / TAA preset). Both reuse the live images
  before the flip. Both MOTION and FSR3 require snapshots even when allocation or hook setup fails. The ring limit is 1920x1080.
- The host check is predictive, as MOTION's is. The slot must hold frame seq+1 at this render size
  (`es_build(seq+1)` tags it before chain seq is recorded), and `es_early(seq)` must hold.
- `g_es_last_hit` only becomes seq+1 when the game reaches PSSR in frame seq+1, after the chain is recorded.
  So the GPU confirms it: passes 17/24 compare MOTION's slot tag (`tags[(seq+1)%3]`) with seq+1, and on a
  miss they tag the frame STALE, so `fi_resolve` shows the real frame.

Real frames only, made visible:
- Oversize, mismatched or missing input gives real frames.
- A run of 30 PSSR / TAA-mode blocks without an early snapshot sets `g_fsr3_snap_missing` (or
  `g_fg_snap_missing` for MOTION). The Frame gen row then shows `NO EARLY SNAPSHOT`, and the log gets
  `fsr3: PSSR without an early snapshot - real frames` once.
- **`/data/ps5-fg-noearlysnap` + PSSR = no frame generation** for FSR3 and MOTION.
- The refusal helps name LSFG only when it is offered, and live FSR3 only when it can run.

Depth extent:
- Live FSR3 needs depth == motion.
- MOTION requires equal extents for reduction. At up to 1080p it also accepts covering 1920x1080 or 2560x1440 depth views with the existing top-left origin.
- A differing depth is logged.

Console checks before release:
- Pro PSSR: check the `mvfg: PSSR motion AxB depth CxD` line.
- Pro PSSR: check `g_fsr3_snap_blocks` vs `g_fsr3_live_blocks` (live must stay 0).
- F4s timestamps at 1440p (BC-250: +183.72 us median vs the +100 us target).
- The other 22 FSR3 passes keep the v1.4.5 binaries bit for bit.

The Base PS5 FSR3 boot confirmed live pass 11 at 1440p. See the measurements above.

## Registration and first-stage relocation after v1.4.5

PPSA38500 01.002.001 has final-page padding at [0xE7C54E8, 0xE7C8000).
The loader ends at 0xE7C5A58. Registration now uses [0xE7C5A80, 0xE7C5EE8)
and the first stage uses [0xE7C5F00, 0xE7C6000), ending where Custom radio
starts. The 872-byte fixed record is unchanged. Hook2 counts all calls and
logs the first four instead of 30. Keep the validated startup snapshot.
Use matching module and payload builds, including the rebuilt hook.

Set `VIPATCH_MAP` and `VIPATCH_XML` to the local VI-Patch 1.9.5 caves.map
and PPSA38500.xml when running `bash native/one/tests/run_user_patches_test.sh`.
The seven protected ranges are disjoint from all 75 reservations. Optional
Series settings and the live FOV patch still use conditional/shared slots.
Host verification covers the map and XML, not live console behavior.

Current layout (end exclusive): `reg_shared` [0xE7C5A80, 0xE7C5EE8), 1,128 B
(872 B fixed record plus a 4-entry `h2` ring); `stage_shared` [0xE7C5F00,
0xE7C6000), 256 B. Both have 0 B overlap with all 75 VI-Patch 1.9.5 rows,
Custom radio included. Nothing is written at 0xE7C6000 or 0xE7C6C40 any more.

Layout tag: `native/m2r/reg_layout.h` defines `HX_REG_LAYOUT_TAG` (kept out of
`reg_shared.h` so the hook blob hash is unchanged). The module carries it
and the payload refuses, before writing anything, an embedded module without
it (stale `vk.bin`), and a game whose older hook record sits at the legacy
0xE7C6000. A module that finds that legacy record writes a `PAYLOAD/MODULE
LAYOUT MISMATCH` line to `ps5-lsfg-err.txt`. The frozen `VARIANT=60` module
predates the relocation and is refused. No game memory is added.
An unreadable current or legacy registration also stops preflight before cave selection. The log identifies the address.

Checks outside the three RC1 timing sessions

- `native/m2r/stage_blob.h` was rebuilt with clang 22.1.2 (was 18.1.3). The
  source did not change, but the machine code did (696 B, reordered loop) and
  the timing logs do not identify the stage used. Smoke-test the code-memory first stage on Base
  PS5 at first launch before release.
- Launch with VI-Patch 1.9.5 incl. Custom radio and Gyro aim enabled; confirm
  registration, frame generation and radio playback.
- Deploy module, payload and auto ELF from the same build.

## v1.5a menu scratch

The menu thread snapshots the displayed rows under the pad lock, releases it and renders one
128-pixel tile row at a time. It publishes each back picture once. The 2,359,296-byte shared
strip fits the 18-tile stats bar. The menu takes nine passes and the corner or banner takes two.
The allocation request falls from 25,165,888 to 18,088,000 bytes including alignment, saving
6.75 MiB. Actual pool reservations depend on allocator policy.

Run `bash native/m3b3/tests/run_menu_banded_test.sh` for the host differential and CPU benchmark.
SDR stores alpha in color. HDR uses a separate alpha plane. Existing VI-Patch reservations are unchanged.

## HelixFX v1.4.5 — reset safety and crash diagnostics

Host-verified only. The Base PS5 720p → 1080p crash still needs live validation.
Render, output, same-size and R1 requests wait for TAA warm-up and chain retirement.
Unsubmitted builds cancel immediately. A submitted block still outstanding at 5 s
keeps the game on TAA and the reset deferred until retirement. If the marker
stalls and fewer than 30 upscaler calls arrive, the worker requires both 10 s
and a GPU flip label four flips beyond the drain target. Diagnostics
record stalled drains at 5 and 30 s. The render hook posts
the reset at its end, with a 500 ms worker fallback. Frame generation waits for 30
stable flips after completion. Held effect memory waits for a frame end (1 s fallback).

With FG on, the worker holds generation before chain drain, stops early snapshots,
and waits for present completion, GPU retirement and three real-only flips. A
stopped loop skips only the flip count. Actual inline submissions remain tracked
after slot reuse. Deferred heap reclaim and its kernel-free sample precede the
reset request. Canceled releases finish when quiet or after the hold clears.

A stalled FG drain logs at 5 s and abandons an unposted request at 30 s. A quiet
request refused for 15 s waits for a new pick. Exhausted retries and a stuck
OFF selection no longer keep FG stopped. The worker reasserts the flip rate
after resets, registration changes or a frame gap longer than 500 ms.

Unexpected registration count or handle changes hold FG and reset requests for
3 s. The worker allows one same-handle registration during a requested 4K output
transition. Five changes in 30 s suspend the guard until 30 s of quiet. Remote
Play may leave registration untouched. The stress harness checks klog separately,
saves worker tails and flags events within 10 s of resets, allowing for command
and log latency. A display-only event on a planned output transition warns
because its source is unknown. Remote Play or pad removal invalidates successful
samples. Failures keep their verdict and include the event context.

The menu writes one selection per generation. Turning off frame generation releases
the startup hold on 4K. The staged route checks the actual 720p or 1080p render and
memory before opening 4K. A failed output stays off until a new pick. LSFG checks
the applied output even on GAME TAA.

The canonical LSFG build ignores the live `/data/ps5-fg-nobarrier` override.
LSFG 4.0 needs device barriers before recording and checks every dispatch fence
before publishing, including in `nobatch` mode. A failed fence check discards the
block and disables LSFG for that session. Real frames remain available.

Model E validates UBO patch words, descriptor coverage and buffer ranges before
compilation. Pool checks include the initial plan, four copies each of the odd
and even plans, and any stability filter sets. Model K refuses reflection table
overflow. If LS1 setup fails, Hybrid releases its optional resources before using
EASU. The K packer's `--all` reports unsupported trace folders and publishes
verified files without replacing different existing outputs.

Comparison grabs require copied frames with generation off. A staged comparison
reserves its buffers before the delay and waits for presentation and writing to finish.
A frozen capture warns after 20 s of waiting for the writer. After 120 s,
frame generation resumes and the files may tear. The writer retains the
backend and blocks another freeze capture until it finishes. The screenshot manifest separates
capture settings from later status.

An unmatched PSSR size call expires on the next size call or two idle teardown
polls. A delayed matching write still fills its reservation with NOPs. Trainer
and look retry temporary startup failures before patching.
Live FG teardown drops raw HDR views before destroying their backend.
Registration addresses survive a lost registration signature. VI-Patch Custom radio still shares 0xE7C6000..0xE7C6B00 with the
launch hook. Its song data also overlaps the last 128 bytes of the optional
stage. The loader warns on detected PS Patch System conflicts.

For lossless shots, create `/data/ps5-fg-shot-clean` before arming F4v. This
suppresses stats and banners only on shot copies and retries dirty copies.
Close the menu separately. The manifest records `clean=1`.
`/data/ps5-fg-tr-freeze` holds the story-mode clock while present, overriding
the menu row. Removing it releases the hold once. With the trainer tick ready,
write `burrito` to `/data/ps5-fg-tr-vehicle` and create `/data/ps5-fg-tr-spawn`
for one spawn request. The worker defers it during resets and drops it after
30 seconds if still blocked.

SIGSEGV, SIGBUS, SIGILL and SIGFPE retain the register and raw dumps. The first
handler closes the register file before optional reads. The additional
`/data/ps5-framegen-logs/ps5-lsfg-crash-diag.txt` records reset state and readable code
and register windows. PS5 signal delivery and dump readability remain unverified.

### Dark-spot fix (`hx_df`), v2.1

One render-resolution compute block ahead of Model E lifts dark holes in the
game's colour (`native/m3b3/fsr4/hx_df.comp`, `hx_df.inc`). Without any fix, 3x
(720p → 4K) leaves about 3.4 times the hole area of 2x in the replay. v1 only accepted
holes up to 3x3, but at grazing angles most of the dark area is in wider streaks.

- Reversed device depth is affine on a plane, so the second difference of depth
  finds the ground. There the hole may have any width: it is compared with the
  running mean and with the mean of its neighbours. Elsewhere the v1 rule stays.
  A thin object in front of both its neighbours is never lifted.
- On planes the history is the mean of the unfiltered colour (up to 16 frames).
  An accepted dark texel no longer becomes the reference.
- The limits follow output/render ratio, from 1.33x to 3x. OFF is a copy.
- The UBO tail is 64 B, depth is binding 6, the images are still 3 x RGBA16F.
- v2.1 (speed): a texel that is not dark against its history reads 3 to 6 texels
  (v2: 16). Only dark texels read the 9 depths and their neighbours, and the 5x5 ring
  is sampled at 8 of its 16 texels. Off the planes the history is now the mean too.
  Desktop GPU time at 1080p: 32-48% below v2, 56 VGPRs (Wave32), no scratch. A 5-tap
  depth test was rejected: it lifts slanted poles 2-3 texels thick.
- Cost of the stronger levels: a new thin shadow or decal on the ground appears
  up to 8 frames late, and thin moving print fades (HIGH most of all).

### HELIXSR E FAST (v1.4.8)

A separate Upscaler entry (stats bar `E FAST`, status `helixsr_fast`) from HELIXSR E's own `.hxbin` packs for
1440p. The Base PS5 RC1 sessions covered all three render sizes at 4K output. HELIXSR E is unchanged.

- **Output 4K** (720p, 1080p or 1440p render): the 1440p pack, every pass of the network, into a 2560x1440 RGBA16F
  image, then one step to 4K (`1440P to 4K`): CATMULL-ROM (default), LANCZOS2-AR, JINC2-AR, EASU, or LS1 with the
  user's `ls1.pack` (+42 MiB, a chain reload). The four filters switch at the next block. Without LS1's pack or memory,
  Catmull-Rom runs and the row says so.
- **Output 1440P:** the same driver calls as HELIXSR E. The finish row reads `NOT AT 1440P`, its pick is kept.
- **Apart from K HYBRID:** own row, switches and default (`/data/ps5-fg-upscaler-helixsr-fast`,
  `-hx-fast-finish-lanczos`, `-jinc`, `-easu`, `-hx-fast-ls1`; preset keys `upscaler=helixsr-fast`, `fast-finish`).
  Only LS1's pack and its sharpness switches are shared. The Dark-spot fix covers E and E FAST. On a Pro in TAA mode
  the page is full, so there its level is set by switch.
- **Code:** family 5, `fsr4/hx_fast.inc` (rows, switches) over `fsr4/hx_finish.inc` (the finish, shared with
  K HYBRID). `run_hx_fast_test.sh` records the driver calls: HELIXSR E's are byte-identical with and without E FAST.

BC-250 at 1850 MHz, network and finish, Catmull-Rom:

| Input to 4K | E FAST | Against HELIXSR E at 4K |
|---|---:|---:|
| 1440p | 2.847 ms | -31.3% (4.142 ms), -98 MiB |
| 1080p, Dark-spot fix MED | 2.980 ms | -29.4% |
| 720p, Dark-spot fix MED | 2.257 ms | -44.6% |

With LS1, 1440p to 4K took 3.581 ms (-13.5%).

**Dropped: reusing part of the network every other block (R23).** It saved 9 to 13% at 1440p, but after a cut at 720p
the picture stayed 18.3% further from exact E over eight frames (window MAE 0.00405 against 0.00343, repeated).

## HelixFX v1.4.4

Model K accepts verified `720p` and `1080p` BYOF packs targeting `1440p`. Hybrid uses the same
packs and finishes at `4K`. `Render` offers installed inputs (`720P` / `1080P`) and keeps the
current choice when possible; `Keep after restart` preserves the selected input. At a `PERF 720P`
launch, direct K uses the launch size and Hybrid is unavailable. Output stays fixed for each mode.
Native `4K` K remains a separate diagnostic.

**Live Base PS5 verification (`CFI-1014A`, FW 11.40, GTA VI `PPSA38500`, zero game graphics lowered):**
- **Direct Model K (`1920×1080 → 2560×1440`) + `LSFG 3.1`:** `4.84 ms min / 4.95 ms avg` (`+0.12 ms` vs `720p→1440p`'s `4.68 / 4.83 ms` in the exact same scene), `25.27 ms` frame GPU, `37.0 real → 59.6–59.9 total fps` (`38.2–39.1 fps` FG OFF), `377.9 MiB` free VRAM (`208 MiB` pool, `0` build fails / `0` refused).
- **Model K Hybrid (`1920×1080 → 1440p → 3840×2160`) + `LSFG 3.1`:**
  - `Catmull-Rom`: `5.19 min / 5.37 avg ms`, `26.78 ms` frame GPU, `35.3–36.2 real → 60.0 fps`.
  - `EASU`: `5.63 min / 5.76 avg ms`, `27.38 ms` frame GPU, `34.7 real → 59.8–59.9 fps`, `402.0 MiB` free VRAM (`236 MiB` pool).
  - `LS1` (linear anti-ringing): `5.91 min / 6.02 avg ms`, `27.81 ms` frame GPU, `34.0 real → 59.3–59.9 fps`, `358.0 MiB` free VRAM (`280 MiB` pool).
- **`R1` → `ROCKSTAR NATIVE` & reset stability (`v1.4.3e` fix live-verified):** 10 consecutive resets / 9 chain builds including 3× live controller `R1` round-trips (`HXK_HYBRID_1080 ↔ ROCKSTAR NATIVE`) + menu reopen in `1080p` — verified `pool: released` **before** `game reset requested`, post-reset `apply` **before** `slot 10 is back`, `650.5–659.0 MiB` free after every release (`0.0 MiB` leak, `638.0 MiB` largest contiguous block), `0` crashes.

## HelixFX v1.4.3c — R1 compares with ROCKSTAR NATIVE

Host tests only: not run on a console yet. Replaces v1.4.3b's R1 (GAME TAA at the same sizes).

- **R1 on the Upscaling page** takes the game to ROCKSTAR NATIVE (1440p launch render and post, slot 10 unhooked, one
  reset) and back to the picked upscaler (one reset). No pick, switch file or preset changes; frame generation goes on.
- It outlasts closing the menu and its own resets. It ends on a second R1 on that page, a changed Upscaler / Render /
  Output, a game that does not go back to native, or after 120 s.
- A changed pick ends it in the poll that writes the switches, so the game goes from native straight to the new pick.
- Refused on ROCKSTAR NATIVE, and while a pick, a reset or a capture is on its way.
- The model's chain is released at native, as with the Upscaler row, so it loads again on the way back.

## HelixFX v1.4.3b — ROCKSTAR NATIVE, honest Frame gen hint, fast A/B

Host tests only: nothing below has been timed or seen on a console yet.

1. **`ROCKSTAR NATIVE` replaces `OFF` in the Upscaler row** (`NATIVE` in the stats bar). The game renders 1440p with its
   own TAA and its own Catmull-Rom takes that to 4K (`final-scale.md`). `ups=off`, the switches and the presets'
   `upscaler=off` are unchanged; `upscaler=native` is read as the same.
2. **Frame gen hint:** at a 1440p render with MOTION / FSR3 running the row reads `NEEDS LSFG` when LSFG can be picked,
   and `SET RENDER 1080P` when it cannot. The generator that runs counts, not the picked one.
3. **Fast A/B** (rules in `native/m3b3/fsr4/ab_compare.h`):
   - A model's chain stays loaded for 60 s under GAME TAA (was 2 s). After 2 s it goes early if Frame gen waits for
     memory or less than 80 MiB is free; another model or size drains it at once.
   - **R1 on the Upscaling page** compared the running model with GAME TAA at the same sizes (changed in v1.4.3c).
   - Leaving ROCKSTAR NATIVE for a lower render at 4K waits up to 2 s for the 4K gate, for one game reset instead of two.
   - The Upscaler row waits 0.6 s after the last press before anything is applied.
4. **`Hybrid finish` is greyed (`HYBRID K OFF`)** unless the Upscaler is HELIXSR K HYBRID. The picked finish is kept.

## HelixFX v1.4.3 — LSFG 4.0 barrier compaction + Hybrid finish menu row

1. **LSFG 4.0 dependency-level barrier compaction (`301 → 72` drains):**
   - `lsfg4_chain.inc` + `lsfg4_graph.h` + `fsr4_f4t.inc` version transient scratch reads/writes by dependency level and compact redundant per-dispatch `CS_PARTIAL_FLUSH + cache inv` drains at inline PM4 export (`-4,351` PM4 words/block at 25% & 33%, `20,291 → 15,940` words), using existing `lsfg4.pack` and unchanged `12 / 18 / 36 MiB` bounded pools.
   - Diagnostic opt-out: `/data/ps5-fg-lsfg4-nobatch` restores all 301 drains for A/B timing.
   - Live Base PS5 (`CFI-1014A`, `HELIXSR K HYBRID 720p→4K`, zero graphics lowered):
     - **4K 25% (`72` drains):** `3.61 avg / 3.50 min / 3.98 p95 ms` GPU (`shared 2.54 + gen 0.88 + copy 0.19`), down from `6.13–6.39 ms` in v1.4.2 (`-2.52 to -2.78 ms`, `shared` >2× faster), `33/33` warm cache hits in `27.6 ms`, `37.3–37.5 → 60.23 fps`, `386.0 MiB` free VRAM (`8.1 / 12 MiB` pool), `0` errors.
     - **4K 33% (`72` drains, `/data/ps5-fg-lsfg4-flow33`):** `4.16–4.22 ms` GPU (`shared 3.10–3.17 + gen 0.86 + copy 0.19`), `33/33` warm cache hits in `3.9 ms`, `36.10 → 59.51 fps`, `381.7 MiB` free VRAM (`13.6 / 18 MiB` pool), `0` errors.
2. **Upscaling → `Hybrid finish` menu row (`HELIXSR K HYBRID` 1440p → 4K):**
   - Choices: **EASU**, **LANCZOS2-AR** (default), **CATMULL-ROM** (5-tap with bilinear alpha + non-negative linear clamp), **JINC2-AR**, and **LS1** (shown when `/data/ps5-lsfg/ls1.pack` exists).
   - First four switch **live** on the next block (`0 MiB` extra VRAM, no restart, no chain reload); LS1 uses the existing drain and rebuild (`280 MiB` pool, verified `0.0 MiB` leak across `EASU → LS1 → EASU`).
   - With no finish switch, v1.4.8 uses Lanczos2-AR even with an LS1 pack installed. It shares EASU's 28.125 MiB intermediate. LS1 adds 44,237,056 bytes and can exceed the budget with frame generation. An explicit LS1 request still falls back to EASU if unavailable.
   - Switches: `/data/ps5-fg-hxk-finish-easu`, `-lanczos`, `-catmull`, `-jinc`, `/data/ps5-fg-hxk-ls1` (preset key `hybrid-finish`).
   - Live Base PS5 (`CFI-1014A`, same session beside `LSFG 4.0` `4K 25%` `72` drains, `3.47 min / 3.64 avg ms` `gfg`):
     - **Catmull-Rom (clamped):** `5.02 min / 5.12–5.13 avg ms` (`-0.50 ms` vs EASU, `37.94–38.00 fps` real)
     - **Lanczos2-AR:** `5.47 min / 5.63 avg ms` (`-0.02 ms` vs EASU, `37.34 fps` real)
     - **EASU:** `5.42–5.44 min / 5.53–5.65 avg ms` (`37.05–37.56 fps` real)
     - **Jinc2-AR:** `5.71 min / 5.90 avg ms` (`+0.25 ms` vs EASU, `37.23 fps` real)
     - **LS1 Performance (BYOF):** `5.74 min / 5.98 avg ms` (`+0.33 ms` vs EASU, `262.0 / 280 MiB` pool, `36.42 fps` real)

## LSFG 4.0 experimental (F4t, BYOF)

Em Generator, LSFG 3.1 usa `/data/ps5-lsfg/lsfg.pack` e LSFG 4.0 usa
`/data/ps5-lsfg/lsfg4.pack`. O menu oferece a segunda escolha quando o
pacote ABI 2 passa na validação ao iniciar. A escolha grava somente a chave
correspondente, `/data/ps5-fg-lsfg` ou `/data/ps5-fg-lsfg4`.
O worker valida
o pacote antes de liberar o gerador anterior e repete a validação ao montar
a cadeia. A versão 4 exige o store sem MOTION.

| Chave de fluxo em /data | Grafo 4K | Pool além do store de 70 MiB | Dispatches com geração |
|---|---:|---:|---:|
| ps5-fg-lsfg4-flow25 ou nenhuma | 25% | 12 MiB | 301 |
| ps5-fg-lsfg4-flow33 | 33% | 18 MiB | 301 |
| ps5-fg-lsfg4-flow50 (teste manual) | 50% | 36 MiB | 333 |

O player usa uma alocação mapeada com offsets validados nos dois estados,
um pixel de scratch e um anel de UBOs. Após um corte ou mudança de formato,
aguarda a marca da GPU antes de zerar o histórico e retém a geração por dois
quadros. O teste de host usa Vulkan/VMA simulados e aceita um pacote privado
opcional como argumento de `native/m3b3/fsr4/tests/run_lsfg4_chain_test.sh`.
Faltam medições no console, inclusive HDR, descarte de escritas fora do
scratch, uso do cache e memória após trocas ao vivo.

## LSFG 3.1 Performance no Base PS5

O F4t usa o maior espa?o dispon?vel entre blocos liberados e finais de
chunks alinhados. Antes da compila??o, transforma esse espa?o em um bloco
reutiliz?vel de 32 MiB. Se houver s? um chunk e faltar espa?o, a admiss?o
reserva mais 64 MiB para a expans?o. Uma espera inicial por mem?ria pode ser
reavaliada at? o limite de 60 s da inicializa??o.

O F4o reserva 80 MiB para o jogo, 32 MiB para a constru??o e um pool VMA
separado para a cadeia. Os 151 recursos de imagem incluem o pixel preto.
Os 16 buffers de constantes usam 256 bytes cada. O pool inclui at? 4 MiB
para separar buffers e imagens em p?ginas de 128 KiB e arredonda para 2 MiB.
O F4t mede o consumo do compilador ap?s criar o pool. A troca de gerador
aguarda a GPU, desmonta a cadeia e libera o pool antes de liberar o store.

| Extens?o do store | Flow | Imagens com pitch + buffers | Pool |
| --- | ---: | ---: | ---: |
| 3840?2160 | 0,5 | 37.146.880 B | 40 MiB |
| 3840?2160 | 0,375 | 21.588.992 B | 26 MiB |
| 2560?1440 | 0,5 | 16.507.392 B | 20 MiB |

A ?ltima linha ? uma simula??o. O store atual usa 3840?2160 mesmo com
sa?da de jogo em 1440p. Os testes de host em
`native/m3b3/fsr4/tests/run_f4t_test.sh` usam VMA simulado. A confirma??o
de mem?ria e das trocas ao vivo no console continua pendente.

## HelixFX v1.4.1 — Model K Hybrid

Em **Upscaler**, escolha **HELIXSR K** para saída até 1440P ou
**HELIXSR K HYBRID** para 4K. O híbrido precisa do pacote Model K de
1280×720 para 2560×1440. A opção aparece quando o pacote está disponível
e o jogo permite trocar a entrada e a saída. Para testar o K nativo em 4K,
ative `/data/ps5-fg-hxk-native-4k` antes de iniciar o jogo e instale
o pacote correspondente. O marcador é de diagnóstico.

O híbrido fixa a entrada em 720P e a saída em 4K. O estágio 32 grava em uma
imagem RGBA16F de 1440P. No mesmo bloco, uma passagem espacial FP32 grava
no alvo de 4K do jogo antes do pós-processamento e do HUD. A resolução
interna de cada elemento do HUD depende do jogo. O histórico permanece em
R16F mesmo com o diagnóstico RG16F do K comum. A imagem adicional ocupa
28,125 MiB, sem consumir outro slot de imagem externa. O pool estimado
é de 236 MiB, 174 MiB a menos que o K nativo em 4K com entrada 720P.
A reserva de 80 MiB e os limites de geração de quadros em 4K continuam
valendo. Se faltar memória, GAME TAA continua ativo.

O preset aceita `upscaler=helixsr-k-hybrid` e `upscaler=helixsr-k`.
A opção de manter após reiniciar preserva a escolha. O marcador do híbrido
é `/data/ps5-fg-upscaler-helixsr-k-hybrid`. A troca de cadeia usa o
mesmo mecanismo de espera pela GPU e reinicia o histórico.

Para regenerar e validar o shader GPL no WSL, use os comandos abaixo.
O teste do gravador simula as chamadas Vulkan. A qualidade e o desempenho
com geração de quadros ainda precisam de validação no console.

```sh
bash native/m3b3/fsr4/gen_hxk_easu.sh
bash native/m3b3/check_spv_headers.sh
bash native/m3b3/fsr4/tests/run_hxk_easu_test.sh
bash native/m3b3/fsr4/tests/run_model_switch_test.sh
```

### Pesos somente leitura, buffers de exposição e imagens em blocos

**Pesos no binding 14.** `pack_hxkbin.py --ro-weights` gera um pacote opcional.
Nos oito kernels de ENC0-3 e DEC3-0, as leituras da tabela estática de pesos
(papéis r0, r1 e r13) passam para o binding 14, declarado `NonWritable`. O
compilador pode então usar o cache escalar. O binding 14 aponta para o mesmo
buffer e a mesma janela do binding 12, sem memória adicional. O empacotador
(`tools/helixsr-byof/ro_weights.py`) recusa o pacote se o módulo não for um dos
oito conhecidos, se algum store usar a cadeia redirecionada, se outra parte do
quadro endereçar a tabela ou se `spirv-val` falhar. Na BC-250, a mesma divisão
reduziu o tempo de GPU do K de 720P para 4K em 5,58% sem mudar a saída. No PS5 o ganho ainda
não foi medido.

O pacote novo exige HelixFX 1.4.1. As versões anteriores o recusam pelo cabeçalho
e mantêm GAME TAA. A 1.4.1 continua aceitando os pacotes antigos.

O `ps5vk` nunca invalida o cache escalar (GLK). Sua barreira usa só GLV e GL1, e
`ps5vk_flush_cpu_cache` age na CPU. Por isso, cada bloco de uma cadeia com pesos
somente leitura começa com um ACQUIRE_MEM (`GCR_CNTL 0x20380`) depois da barreira
de abertura. É o mesmo pacote que o jogo grava antes da passagem de saída do TAA.

**Buffers de exposição.** Os dois buffers de 8.294.400 bytes passaram a 65.536 bytes
cada. O shader de soma grava uma palavra por grupo (450 em 1440P, 113 em 4K), a
redução lê essa contagem e grava uma palavra, e o último estágio lê uma palavra. O
tamanho menor só vale quando os três shaders têm os hashes analisados. Caso
contrário, o runtime mantém o tamanho da captura.

| Cadeia (R16F) | Antes | v1.4.1 | Com `hxk-tiled` |
|---|---:|---:|---:|
| K 720P para 1440P | 224 MiB | 208 MiB | 218 MiB |
| K 720P para 4K | 426 MiB | 410 MiB | 418 MiB |
| Híbrido | 252 MiB | 236 MiB | 246 MiB |

**Diagnóstico `/data/ps5-fg-hxk-tiled`.** Cria as imagens 82 a 86 com uso
COLOR_ATTACHMENT, o que faz o `ps5vk` guardá-las em blocos de 64 KiB em vez de
linhas. Fica desligado por padrão. A troca ao vivo espera a GPU e reconstrói a cadeia.
O log `ps5-fsr4-f4.txt` mostra `K images 82-86: linear` ou `tiled`. O teste A/B/A
precisa ser feito no console, pois o RADV da BC-250 já usa blocos.

## LSFG Performance local (HXLSFG01)

O build F4t usa apenas `/data/ps5-lsfg/lsfg.pack`. Gere o pacote no PC com sua
própria cópia do arquivo e informe a versão instalada. Exemplo para 3.1

```sh
python tools/helixsr-byof/pack_lsfg.py --dll "<path-to-local-dll>" --ls-version 3.1 --out lsfg.pack
python tools/helixsr-byof/pack_lsfg.py --inspect lsfg.pack
```

Transfira apenas o pacote para o console. Mantenha ambos os arquivos privados.
O empacotador aceita os rótulos 3.1, 3.2 e 3.3, extrai os 25 recursos SPIR-V
nativos do perfil FP16 Performance e reorganiza os bindings uma única vez.
Ele usa `spirv-val` quando disponível. O rótulo é informado pelo usuário.
Os testes sintéticos não confirmam a compatibilidade de cada versão real.

O worker confere tamanho, tabela e SHA-256 antes de criar os módulos. Cada
shader passa por CRC32 e validação estrutural em até 512 KiB de memória
temporária. Os checksums detectam corrupção e não autenticam a origem.
O caminho F4t exclui o leitor de DLL da compilação. Se o pacote falhar,
o worker descarta os módulos parciais e segue as regras existentes do gerador.

Com Frame Gen ligado, a troca entre LSFG e MOTION, MOTION-X ou FSR3
passa pelo mesmo procedimento de desligamento seguro. O worker valida o
pacote antes de liberar o gerador anterior. Se a montagem falhar depois
disso, tenta reconstruir o gerador anterior. Sem confirmação de conclusão
da CPU e da GPU, os recursos ficam retidos. Para tentar novamente depois
de corrigir o pacote, saia da opção LSFG e volte a ela.

O cache de shaders do F4t compartilha o diretório do jogador em
/data/ps5-framegen-cache/. O marcador /data/ps5-fg-no-shader-cache desativa
o cache. O log F4t registra acertos, falhas e o tempo de leitura. As medições
em host não confirmam o tempo de troca no console. A troca ao vivo usa o
layout x2. O pedido automático de x3 no modo 40→120 vale para FSR3 ao
iniciar em 1440p. O LSFG desta versão gera no máximo um quadro por quadro real.

```sh
python3 -B tools/helixsr-byof/test_pack_lsfg.py
bash native/m3b3/tests/run_lsfg_byof_test.sh
bash native/m3b3/tests/run_f4fg_live_switch_test.sh
bash native/m3b3/fsr4/tests/run_shader_cache_test.sh
bash native/m3b3/tests/run_lsfg_patch_test.sh
bash native/m3b3/tests/run_menu_test.sh
```

## HelixFX v1.3.2 - validação local

O Model K usa R16F nas imagens de histórico 84 e 85, com o dobro da largura e da altura da saída.
Os pacotes BYOF e os kernels permanecem iguais. Para comparar no console, crie
`/data/ps5-fg-hxk-rg16f` para usar RG16F ou remova o marcador para voltar a R16F.
O worker aguarda a conclusão da cadeia em uso antes de reconstruí-la. Com entrada 720P,
os testes de dimensionamento indicavam 224 MiB para 1440P e 426 MiB para 4K (antes 280 e 554 MiB). A v1.4.1 usa 208 e 410 MiB.
São estimativas do pool. O alinhamento real depende do driver.

O jogo mantém uma reserva de 80 MiB na admissão dos pools. O cálculo usa o modelo,
a resolução e o gerador selecionados. Se faltar memória, GAME TAA continua e o worker
reavalia cada variante a cada dois segundos. Ele tenta de novo quando a memória comporta o
pool e a reserva ou quando o maior bloco ou o total livre cresce pelo menos 16 MiB.
Sem confirmação da GPU, os recursos ficam retidos. Após três segundos e 30 quadros,
um marcador posterior da mesma fila também confirma a conclusão. O log `ps5-heap.txt`
registra as alocações diretas fora da seção crítica do heap.

Com geração de quadros, escolher saída 4K mantém o render em 1080P ou 720P. Escolher 1440P
depois pausa a geração nos modos que exigem até 1080P. LOCK 60 FG preserva o gerador escolhido
e o FSR3 atualiza o histórico mesmo nos quadros sem interpolação.

Game TAA começa em SKIP com a cadeia neural ativa. RUN no menu ou `/data/ps5-fg-fsr4-run-taa`
mantém o TAA do jogo. Antes de uma troca planejada, o jogo volta a executar o TAA por oito
chamadas ou até um segundo se o jogo estiver pausado. Falhas inesperadas de inserção ainda podem
mostrar histórico antigo. A qualidade temporal, os tempos e as transições no PS5 exigem
validação em hardware. Esta versão foi verificada apenas no host.

O [perfil unificado](workspace.md#model-k) usa BYOF para E, K, FSR4 Lite/Full e Lossless, com self-mount. O K preserva a correção D1 de wave ID. A reflexão só habilita push constants quando o estágio os lê, evitando sobrescrever o binding 32. O patch experimental D2 de SMEM foi removido. A tabela contempla seis pares, com dois layouts verificados no host. Os resultados de console anteriores não validam este ELF.

[Roadmap v1.2 → v2.0](ROADMAP-V2.md) · [FSR4 Full e NT](f4-nt.md) · [Pacote BYOF e desempenho do K](k-bundle-replay.md) · [Replay do runtime K](k-runtime.md) · [Diagnósticos de driver](driver-diag.md) · [Showcase Capture 01 (TAA × E × F4 × K, cena congelada)](showcase-capture-01.md)

[Pasta canônica, build e testes](workspace.md) · Desde 21/12/2026, a árvore local contém também o runtime F8 e o empacotador BYOF. Referências antigas à árvore vizinha documentam ensaios anteriores.

[Model E em Wave32 por padrão, controle Wave64 e tempos no PS5 e na BC250](wave-e.md)

[Pré-exposição, diagnóstico de 512 quadros e teste de memória](exposure-512.md)

[Resultados do teste noturno no PS5](night-quality.md#teste-noturno-no-ps5) · [Guia de testes](GUIA-DE-TESTES.md) · [Frame delivery and timing](loader.md) · [Cost, step by step](loader-costs.md) · [Final scale](final-scale.md) · [Retomada após reboot](RETOMADA.md)

**2026-12-19, base PS5 with FG off.** The [normal build](loader.md)
had 104 MiB more free [launch memory](loader-memory.md) than the earlier
diagnostic. With stats hidden, HX and Lite used native flips throughout
the measured windows at 26.85 and 25.47 ms per real frame respectively.
The residual cost of ViceFX alone remains unmeasured.

**Status (2026-12-18)** — Model E ran live in GTA VI on a base PS5 at
1080p to 1440p with native TAA skipped and MOTION enabled. See the
[live results](COMBINED-F4.md) and [earlier test record](PS5-2026-12-17.md).
Publication drafts are available in [Portuguese](public/ANUNCIO.md) and
[English](public/ANNOUNCEMENT.md), with [credits](public/CREDITS.md).

Load times, memory and room for frame generation are in
[loader memory](loader-memory.md).

### Combined F4 build

Use [the combined F4 instructions](COMBINED-F4.md) for the menu with
FSR4 (SOLIZ Lite), FSR4 FULL and HELIXSR E. The previous dedicated
HelixSR ELF remains available separately.

### First live F4 build

The local [live build notes](LIVE-F4.md) cover the Model E-only F4
variant, activation, fallback and verification. The first ELF compiled
and passed package checks. Live execution is pending on the console.

### Earlier console diagnostic

The local `artifacts/ps5-mvlo-compact/helixsr-1440p-history-rgb.elf`
combines the 1080p to 1440p gap capture with the RGB composition pass.
It runs off-screen with embedded inputs. Game TAA and the displayed image
remain unchanged. See [validation and limitations](PS5-2026-12-17.md#history-rgb-console-build).

### Five-frame temporal test

The temporal test keeps the same Model E feature, history images and 16 pipelines
alive through five frames. Only the synthetic red pattern changes. Depth is
constant, jitter and motion vectors are zero. This stresses history when the
current input changes without a corresponding motion vector. It does not
measure game motion quality or frame rate.

| Frame | Pattern shift (pixels) | Reset | Passes | BC-250 vs Windows max absolute channel difference |
|---|---:|---|---:|---:|
| 0 | 0 | yes | 19 | 0.000977 |
| 1 | 3 | no | 14 | 0.015869 |
| 2 | 6 | no | 18 | 0.061523 |
| 3 | 0 | no | 14 | 0.067139 |
| 4 | 0 | yes | 18 | 0.000977 |

On Windows the standalone replay matched the DLL byte for byte on every
frame. A separate DLL evaluation resetting every frame differed on frames
1–3 only. Frame 4 matched frame 0 exactly. BC-250 repeated deterministically
and produced identical results with both submission modes and with native
R16F versus the RG16F workaround. The cross-device history differences
remain unexplained.

### PS5 temporal run 1 — build 3c249bb9

The console completed 83 passes with 16 pipelines and zero compiler arena
misses. The input matched the bundle and the 3,317,760-byte readback contained
five finite frames. Frame 0 matched the previous single-frame PS5 result.
With the original pattern restored, frame 3 differed from frame 0 at 82,605
of 82,944 pixels. Resetting history on frame 4 restored frame 0 byte for byte.

| Frame | Max absolute difference vs BC-250 | vs Windows DLL |
|---|---:|---:|
| 0 | 0.000977 | 0.000977 |
| 1 | 0.001465 | 0.015869 |
| 2 | 0.025635 | 0.061523 |
| 3 | 0.033936 | 0.066650 |
| 4 | 0.000977 | 0.000977 |

History and reset behavior are demonstrated. Numerical parity is unresolved.
The next console comparison uses the same capture with batched dispatches.

### Temporal diagnostics and timing — build 789f8d10

Profile mode submits all compute passes for one frame together, with separate
submissions for setup, input and readback. The per-frame time measures queue
submission through idle on the CPU, including driver and synchronization
overhead. Five synthetic frames at 384×216 cannot predict live performance.

**PS5 profile run 1.** All 83 passes completed with zero compiler arena
misses. The five batched outputs matched the previous per-pass PS5 run
byte for byte. Submit through idle took 56.190, 26.354, 29.944, 27.352
and 30.782 ms. Frames 1–4 averaged 28.608 ms. These are wall times on
the CPU. Later timestamp tests below separate GPU time from host timing.

Both scalar exposure channels and the RG history matched both desktop
hosts on every frame. Against BC-250 the feedback image differed in 180
channels on frame 1 and 112,246 on frame 2. Feeding the previous PS5
feedback into the Windows replay reduced mean absolute output error
against PS5 from 0.000423949 to 0.000020777. This demonstrates propagation
through feedback without identifying the initial numerical cause.

Build the desktop replay with HELIXSR_PROFILE instead of HELIXSR_STEP and run
it in the sequence directory. Save the BC-250 state.bin there as bc-state.bin.
Windows still matches the DLL exactly. BC-250 matches the earlier step-mode
result and two BC-250 runs produced identical intermediate states.

Both scalar exposures and the RG history agreed between hosts. On frame 0,
the converter RGBA image agreed but the feedback image differed by up to
0.00048828125. The latter is sampled on the next frame. The first differing
operation inside the network has not been isolated.

Run the Windows profiler with `--history state.bin` to restore its own prior
feedback and check controlled.rgba16 equals replay.rgba16. Substituting only
the previous feedback with `--history bc-state.bin` reduced mean absolute
output error against BC-250 from 0.000421067 to 0.000020086 over five frames.
No override is compiled into the PS5 test.

Use `--profile` for stage_ps5.py and package_test.py. The separate bundle
under `artifacts/ps5-profile/` reuses `/data/helixsr-sequence.bin` and writes
`/data/helixsr-profile.rgba16` (3,317,760 bytes) and `/data/helixsr-state.bin`
(8,294,440 bytes). Compare the former to the previous console sequence using
`compare_output.py --frames 5` and the latter to each host with
`python -B tools/helixsr/compare_state.py <console-state> <host-state>`.
State order per frame is two exposures, converter RGBA, feedback RGBA and
the written RG history.

Use isolated copies of the reference executable, DLL and wave64 INI under
`artifacts/sequence` and `artifacts/reset`. Run with `--sequence` and
`--reset-all` respectively. Compile the sequence folder with compile_frame.py
and use its header and frame.bin for both desktop replays. Save the BC-250
readback as `artifacts/sequence/bc.rgba16`. Use `--sequence` on stage_ps5.py
and package_test.py around the same build as below. The new bundle is
`artifacts/ps5-sequence/`. It uses distinct files `/data/helixsr-sequence.bin`
and `/data/helixsr-sequence.rgba16`. Expect 83 passes, 3,317,760 bytes and
five consecutive 384×216 RGBA16F frames. Pass `--frames 5` to compare_output.py.
The original single-frame bundle stays in `artifacts/ps5-test/`.

### Console run 3 — base PS5 11.40, PPSA38500 01.002.001

Build 9645bcb6 created 16 pipelines, recorded zero compiler arena misses,
completed 19 passes and saved a 663,552-byte 384×216 RGBA16F image. The
readback and success log had matching timestamps. All channels were finite.
Of 331,776 channel values, 30 differed from BC-250 and 1,772 from the Windows
DLL. Maximum absolute error versus either was 0.0009765625. The synthetic
readback was temporarily made readable for FTP and restored to mode 0600.
This verifies a single 256×144 input frame. Live game inputs, temporal
history, presentation, performance and frame generation remain untested.

### Console run 2 — base PS5 11.40, PPSA38500 01.002.001

Build ac1459a5 created all images and reached pipeline 152 (15 of 16,
the wave64 k5 output pass). No dispatch was submitted. The final pipeline
message preceded descriptor layout creation, so it does not identify the
exact failing API. The game exited and the kernel log reported SIGSYS.
The heap log recorded 20 refused allocations, including a 6,768-byte realloc,
with its last modification one second after the final tester message.

The test had reserved the F1 compiler arena but omitted the allocation scope
used by both FSR4 F1 and F4. The revised test enters that scope around
vkCreateComputePipelines, restores it before error handling, and reports
capacity, usage, peak live bytes and cumulative misses. Compare the timestamps
of helixsr.txt and ps5-heap.txt on each run because an old heap log can persist.
Run 3 completed after this change, consistent with allocation pressure.

### Console run 1 — base PS5 11.40, PPSA38500 01.002.001

The worker started and stopped at `vkCreateImage` with
`VK_ERROR_FORMAT_NOT_SUPPORTED` (-11) before pipeline creation. The frame file
matched the PC copy. The first log did not identify the failing image.
Three images requested storage usage with R16_SFLOAT, which the driver format
table only supports for non-storage uses. The revised replay uses RG16_SFLOAT
for those images and matching views, preserving the scalar in R. It logs each
image's dimensions, formats and usage before creation. The small wave64 test
matched the previous output byte for byte on each of the RX 7800 XT and BC-250.
Console confirmation is pending. The loader notification is not a result.
This test bypasses the ViceFX menu and the live frame-generation path.

## First PS5 test

The private bundle is in `artifacts/ps5-test/`. It uses ViceFX's existing
GTA VI loader for PPSA38500 with the game fingerprint check intact. This is
a synthetic workload inside that host. It runs once on a worker in place of
frame generation. There is no visible change to the game image. An unsupported
shader or driver fault could hang or close the game. Use a test session with
no unsaved progress.

1. Place `helixsr-frame.bin` at `/data/helixsr-frame.bin` on the console.
   Keep the paired `helixsr-test.elf` and input together. Check the bundle
   against `sha256.json`. Keep `reference.rgba16` on the PC.
2. Use the existing ViceFX tester workflow with this ELF and the supported
   game build. The test uses the base-console pool setting and records each
   pipeline and submission in `/data/ps5-framegen-logs/helixsr.txt`.
3. Collect that log and, if present, `/data/helixsr-result.rgba16`. A complete
   readback has 663,552 bytes. Confirm the log reports a saved readback for
   this run before comparing. From the repository root run
   `python -B tools/helixsr/compare_output.py artifacts/helixsr-result.rgba16 --reference artifacts/ps5-test/reference.rgba16`.
   The default requires exact numeric equality and also reports byte equality.
   Record differences before interpreting them. Cross-GPU tolerances are open.

The first run targets 256×144 to 384×216, wave64, 19 passes, one submission
per pass for fault isolation. It uses the advertised fixed subgroup on ps5vk.
Confirm actual compiler wave size, descriptor arrays and 256-thread workgroups
on the console. After that, implement dynamic frame inputs, temporal history,
resource retirement and live game integration. The single-shot test keeps its
Vulkan objects for the process lifetime.

## Verified standalone path

The Windows reference executable calls the local 3.4.1 DLL's NGX Vulkan
interface with a synthetic linear HDR pattern, constant inverted depth, zero
display-resolution motion and reset history. Its Vulkan callbacks record the
actual layouts, shaders, transfers, arguments and prepacked weights. The
standalone executable has no NGX or DLL dependency. It generates the inputs
again and executes the recorded compute plan. The frame payload contains
no reference output. The existing weights and SPIR-V are unchanged.

| Test | RX 7800 XT versus DLL | BC-250 RADV versus Windows |
|---|---|---|
| 256×144 to 384×216, wave32 and wave64 | byte-identical | max absolute channel error 0.0009765625 |
| 1280×720 to 1920×1080, wave64, 20 passes | byte-identical | max 0.001953125, mean 0.000001744 |

Two consecutive BC-250 results matched each other for each configuration.
At 1080p seven channel values exceeded 0.001 absolute error. These tests
cover a synthetic first frame only. Required subgroup size is significant.
Omitting it produced unstable encoder outputs on the RX 7800 XT.

### Reproduce privately

Use the public NGX headers under `artifacts/ngx`, a Vulkan 1.3 include tree
and the Vulkan loader. In the commands below `CXX` is MinGW g++ on Windows,
`VK_INC` is the Vulkan include directory and `VK_LIB` is the loader library.
Copy the **installed** Model E DLL with the appended network and its INI into
`artifacts/` and select WaveSize 64 in that copy. Never run the capture in the
game installation. For 1080p use a separate directory beneath artifacts, pass
`--1080p` to the reference executable and give that directory to compile_frame.

```sh
$CXX -std=c++17 -O2 -I "$VK_INC" -I artifacts/ngx tools/helixsr/reference.cpp "$VK_LIB" -o artifacts/ref.exe
(cd artifacts && ./ref.exe)
python -B tools/helixsr/compile_frame.py
$CXX -std=c++17 -O2 -DHELIXSR_STEP -I "$VK_INC" -I artifacts -I tools/helixsr tools/helixsr/replay.cpp "$VK_LIB" -o artifacts/replay.exe
(cd artifacts && ./replay.exe)
python -B tools/helixsr/compare_output.py artifacts/replay.rgba16
```

The compiler requires both shader inventories. It verifies every shader by
digest, checks descriptor coverage and links the header to frame.bin with a
checksum. Rebuild the executable after every capture. For Linux run the same
replay source and generated header against libvulkan.so.1. No DLL is needed.

For a console build, use a clean LF checkout of upstream files under
`artifacts/ps5-build` with the dependencies in BUILD.md. The staging script
replaces the isolated copy of the F1 test and its loader identity check only.
Build under WSL with PS5SX2 and LLVM_BIN set and the SDK tools on PATH.

```sh
python -B tools/helixsr/stage_ps5.py
(cd artifacts/ps5-build && G6_FSR4_F1=1 SF_POOL_BYTES=0 bash toolchain/build-all.sh)
python -B tools/helixsr/package_test.py
```

This repository is a private fork of [windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx)
(GPL-3.0) with a separate effort on top: **run HelixSR's DLSS Model E reconstruction network on a
jailbroken PS5** through ViceFX's FSR4-style compute-chain machinery.

## Objective

- Port **DLSS Model E** (NVIDIA DLSS 310.7.0 network as packaged by HelixSR 3.4.1) to the PS5 first;
  **Preset K** (DLSS 4) is the later target.
- Reuse HelixSR's **Vulkan build** artifacts: the SPIR-V kernels (`hx_vk_pak`) and the weights blob
  that HelixSR's setup builds locally from NVIDIA's DLSS DLL. Do **not** port HelixSR's closed
  DLL/host.
- Write a ViceFX chain backend in the style of `native/m3b3/fsr4/`: a generator that turns the SPIR-V +
  weights into C tables (`gen_f4_h.py` -> `fsr4_f4_data.h`), and a runtime that injects the dispatches
  into the game's frame (`fsr4_f4.inc`).
- Reference for behaviour/timings: HelixSR running on the BC-250 (RADV GFX1013) in *Expedition 33*:
  ~1.04 ms 1080p, ~1.60 ms 1440p, ~3.40 ms 4K (from `artifacts/reference/helixsr.log`).

The network on the BC-250 is: `weights 1903872 bytes, 397 shaders (pack version 2)` (from `helixsr.log`).

## Where HelixSR came from (BC-250)

Per-game install by `bc250-control-center` (release 3.4.1), not system-wide:

```
~/.local/share/Steam/steamapps/common/Expedition 33/Sandfall/Binaries/Win64/
  HelixSR/helixsr.dll   44,953,724 B = [13,250,048 B DLL+archive][weights][pak][HXSRNET1 footer]
  HelixSR/helixsr.ini, HelixSR/helixsr.log
  dxgi.dll (OptiScaler), OptiScaler/custom/...
```

Footer layout (from `setup/helixsr_setup.py`): `[DLL][archive][weights][pak] HXSRNET1 u64 weights_size
u64 pak_size u64 version(1)`. The BC-250 build was made **without `--vulkan`**: 397 DXIL entries, no
`hx_vk_pak` entry (embedded pak 29,799,772 B, sha256 `3ed3d04496e531fb71909c0226a6f008f2fe79008fdf1ce392f7b31d71b27ec0`,
still on the BC-250 at `~/helixsr-extract/`).

## The artifacts in `artifacts/` (gitignored, local only)

The Windows PC's HelixSR build cache
`%LOCALAPPDATA%\HelixSR\build-cache\network\9361d4c7ca6789d5ee973ff607a4f2f5\` was built **with
`--vulkan`** and carries the same weights (identical sha256), so it is the source of the SPIR-V pack.

| File | Size | SHA-256 | Notes |
|---|---|---|---|
| `model-e/helixsr_weights.bin` | 1,903,872 B | `762adfde720035f7ac43910846e0ce6826c239bcd41f863196f77c547ae57153` | same as embedded in the BC-250 game DLL |
| `model-e/helixsr_kernels.pak` | 45,673,281 B | `00d950704a1704ad10e746800a48fb17bb2fc546bace9283ab8067c75f734f3d` | outer `HXSRKPAK` v2: 397 DXIL + `hx_vk_pak` |
| `model-e/helixsr_setup.json` | 292 B | | `source_sha256` `be6e434a94ca32499515eb62ca0e6c274526055d568d0426e4c652dcdfb6ee6e` (DLSS 310.7.0), ptx `sm_89`, `shaders 398`, `wave64/fp32/fp32h true`, `vulkan true` |
| `model-e/spv/` | 212 files | | SPIR-V kernels unpacked from `hx_vk_pak` (54,624,768 B total) |
| `model-e/vk_entries.txt` | | | 225 entries of the vk pack: 212 SPIR-V + 13 `*_split_meta` blobs |
| `model-e/vk_summary.tsv` | | | one row per kernel: local size, shared bytes, PxArgs size, binding counts, caps, extensions |
| `reference/helixsr.log` | 17,749 B | | BC-250 log (network inside DLL, GPU, timings) |
| `reference/helixsr.ini` | 552 B | | BC-250 settings (WaveSize etc.) |
| `reference/OptiScaler-HelixSR-section.ini` | 2,531 B | | OptiScaler `[HelixSR]` block |
| `helixsr-3.4.1-setup/` | 33.5 MB | | copy of HelixSR 3.4.1 `setup/` from the release archive (recipes, PTX->HLSL translator, shader job lists) |

Unpack / summary tools (tracked): `tools/helixsr/unpack_hx_vk_pak.py`, `tools/helixsr/spv_summary.py`.

`hx_vk_pak` container: `HXVKZ1\0\0` + u64 raw size + raw deflate -> `HXSRKPAK` v2 (16-byte header +
40-byte table entries `name[32], u32 off, u32 size`). 15,873,469 B compressed -> 54,634,044 B raw.

Preset K (later): `%LOCALAPPDATA%\HelixSR\build-cache\preset-k\7c820817a51c31a6ffce80ca5b212999\`
(`helixsr_modelk_weights.bin` 4,070,112 B, `helixsr_modelk_kernels.pak` 21,317,856 B) — not copied yet.

## SPIR-V kernel layout (Model E)

All kernels: SPIR-V 1.5, entry point `main`, descriptor set 0 only, no push constants.

| binding | name | descriptor | meaning |
|---|---|---|---|
| 0 | `PxArgs` | uniform buffer, 48–672 B | `struct { vec4<int32> PXP[n]; vec4<int32> PXGRID; vec4<int32> PXSK; }` (`n` 2..41; `PXSK` only k7/k11) |
| 32+ | `PXRn` / `PXTn` | storage buffer / sampled image | read buffers and textures share the slot range per kernel |
| 64+ | `PXWn` / `PXUn` | storage buffer / uniform-constant | write buffers and image UAVs; k7/k11 add `SKBUF` at binding 65 |
| 96+ | `PXSn` | sampler | |

Variant naming: `<family>` = wave32 + fp16; `_w64` = wave64; `_fp32` = no native 16-bit ops;
`_w64_fp32`; some families have `_t16` builds. 81 families, 212 kernels.
Speed build: split-K kernels `k5*_s0..s4` + 13 raw `*_split_meta` blobs (not SPIR-V).

### Core kernels (default variants; see `vk_summary.tsv` for all 212)

| kernel | LocalSize | shared (B) | bindings (incl. PxArgs) | PxArgs (B) |
|---|---|---|---|---|
| k4 | 256x1x1 | 32,768 | 8 | 672 |
| k5 | 256x1x1 | 16,384 | 13 | 672 |
| k5f | 256x1x1 | 16,384 | 13 | 672 |
| k7 | 128x1x1 | 20,484 | 6 | 432 |
| k9 | 256x1x1 | 20,480 | 8 | 672 |
| k10 | 128x1x1 | 16,384 | 8 | 672 |
| k11 | 128x1x1 | 16,388 | 5 (+ `SKBUF`) | 416 |
| u4 | 256x1x1 | 24,576 | 13 | 672 |
| u5 / u5_table | 256x1x1 | 32,768 | 8 | 672 |
| u6 | 256x1x1 | 20,480 | 8 | 672 |
| u10 | 128x1x1 | 16,384 | 5 | 400 |
| k8_rel | 128x1x1 | 11,648 | 18 | 432 |
| c8_* / m8_* / k8_* converters | 128x1x1 | 0–1,600 (k8_rel 11,648) | 12–18 | 432 |
| auto_exposure | 256x1x1 | 0 | 3 | 64 |
| luma_convert | 8x8x1 | 0 | 3 | 64 |
| reduce_sum | 256x1x1 | 144 | 3 | 48 |
| clear_buffer | 16x16x1 | 16 | 2 | 64 |
| copy_exposure | 1x1x1 | 0 | 3 (no `PxArgs`) | — |

`_w64` variants use slightly more shared memory: k5 17,408; k7 20,996; k9 21,504; k10 16,896; k11 16,900.

### Capabilities / extensions

- `Shader`, `Int64` (declared in every kernel), `Float16` + `Int16` (non-`_fp32` variants)
- `Float64` — `auto_exposure` family only (4 kernels)
- `GroupNonUniform` (+ `Shuffle`, `Quad`, `Ballot`)
- `SPV_KHR_compute_shader_derivatives` / `ComputeDerivativeGroupLinearKHR` — 31 kernels
- `StorageImageWriteWithoutFormat`

## How that relates to ViceFX (FSR4 backend)

What the FSR4 backend does today (`native/m3b3/fsr4/fsr4_f4.inc`, generator `gen_f4_h.py`):

- Generator writes `fsr4_f4_data.h` (gitignored): `f4_spv_*` word arrays, `f4_w_*` weight blobs,
  `f4_w_tab`, `f4_var_tab` of chains. Each kernel row: `{name, spv, nwords, gx, gy, nbindings,
  bindings[]}` with `f4_bind {n, kind, role}` and kinds `F4K_SSBO|F4K_UBO|F4K_SIMG|F4K_TEX|F4K_SAMP`.
  `gen_f4_h.py` currently rejects a kernel with more than 12 bindings.
- Runtime builds the descriptor sets itself and records the chain into `F4_RING` command buffers ahead
  of the game (frame worker thread); the render thread applies the block into the game's own command
  buffer (`f4_apply_before/after`). Every dispatch ends with a barrier (`RELEASE_MEM` + wait) which,
  in a replayed block, is rewritten to the block's own fence.
- The chain UBO is a 112-byte `VkBuffer` per ring slot (`F4R_UBO`, `VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER`),
  written by the render thread each frame; `f4_exp.comp` also gets it as an SSBO.

HelixSR's differences to account for:

1. **PxArgs is bigger**: 48–672 B (672 B for most core kernels) vs 112 B. Still a uniform buffer
   (`PxArgs` is binding 0, Uniform storage class), so the 128-byte push-constant limit is irrelevant;
   each block needs a PxArgs buffer big enough (e.g. 672 B) with `PXP`/`PXGRID`/`PXSK` filled from
   host state.
2. **Binding counts**: up to 18 bindings in one kernel (converters `k8_*`/`c8_*`/`m8_*`), 13 in
   k5/u4/k5f, 8 in k4/k9/k10/u5/u5_table/u6. 96 of 212 kernels exceed 12 bindings. Check ps5vk
   descriptor-set limits (and the `gen_f4_h.py`-style 12 cap) before assuming parity with FSR4's
   13/14-kernel chains.
3. **Workgroup sizes**: 256 threads in k4, k5*, u4, u5, u5_table, u6, k5 split kernels, auto_exposure,
   reduce_sum and clear_buffer (16x16). ViceFX's declared device limit is
   `maxComputeWorkGroupInvocations = 128` — RDNA hardware allows 1024; verify whether ps5vk pipeline
   creation or the PS5 shader compiler rejects 256.
4. **Shared memory**: 32 KB (k4, u5, u5_table), 24 KB (u4), 20 KB (k7, k9, u6, k5nx_s*), 16 KB
   (k5, k10, k11, u10, k5nx_s*) vs declared `maxComputeSharedMemorySize = 16384`. RDNA LDS is 64 KB
   per CU; again, the question is whether the runtime/driver enforces the declared limit.
5. **Capabilities**: compute-shader derivatives (31 kernels), Int64 (all), Float64 (auto_exposure),
   GroupNonUniform quad/shuffle/ballot. Check ps5vk / NIR / LLVM support for each.
6. HelixSR's SPIR-V already has its exact binding/register layout (DXC `-fvk-b-shift 0 0`,
   `-fvk-t-shift 32 0`, `-fvk-u-shift 64 0`, `-fvk-s-shift 96 0`, `-fspv-use-unknown-image-format`);
   kernels are untouched.

## Desktop bring-up

Run from the repository root with the local artifacts, Vulkan 1.2 headers and loader.
Keep all binaries under `artifacts/`. Rebuild after changing the generated header.

```sh
python -B native/m3b3/fsr4/gen_helixsr_h.py --clear 1920 1080
c++ -O2 -std=c++17 tools/helixsr/clear_smoke.cpp -lvulkan -o artifacts/clear_smoke
./artifacts/clear_smoke
```

On Windows use the Vulkan include directory with `-I`, link the Vulkan loader
(`vulkan-1.dll` with MinGW), and use an .exe suffix. The RX 7800 XT passed
128x128, 129x129 and 1920x1080. The test fills NET_IN and a 4096-byte trailing
guard with a sentinel, dispatches the original shader, then checks for all zeros
in the padded allocation and an unchanged guard. The NCHW8 clear recipe in
`lib/model/model_gen.inc` needs a pointer fixup. Use byte offset zero for
the descriptor covering NET_IN. Keeping the captured pointer left the sentinel
untouched. Check each future launch for pointer and suballocation offsets.

For other fixed chains, `--jobs artifacts/jobs.json` accepts an ordered array
of objects with `kernel` (SPIR-V filename stem), `grid` (three group counts),
`roles` (decimal binding strings to resource names, excluding binding zero),
and `pxargs` (complete unsigned 32-bit words including grid and any split fields).
The generator checks binding coverage and argument size. The author supplies
the semantics. Keep job files local. Only the clear job has a tested recipe.

`helixsr_f4.inc` records dispatches and updates per-slot mapped arguments.
The caller owns descriptor resolution, pipelines, coherent memory and slot
retirement. This early helper harness is independent of the full fixed-frame
path in `helixsr_replay.inc` and `helixsr_test.inc`.

## Local frame planner

Compile the adapter against the installed setup source. Keep the executable,
JSON and upload buffers in the ignored artifacts tree. On MinGW add `-static`
and use `plan_model.exe` for the output.

```sh
m=artifacts/helixsr-3.4.1-setup/lib/model
c++ -std=c++17 -I "$m" tools/helixsr/plan_model.cpp "$m/model.cpp" -o artifacts/plan_model
python -B tools/helixsr/export_plan.py 1280 720 1920 1080 --frame 0
python -B native/m3b3/fsr4/gen_helixsr_h.py --jobs artifacts/model-e/1280x720x1920x1080-frame0-helpers.json
```

The adapter uses setup defaults (HDR, display-resolution motion, inverted depth,
auto-exposure), zero jitter, unit pre-exposure and reset on frame zero. Use frames
0, 1 and 2 to inspect creation, exposure reuse and refresh. The main JSON is
a diagnostic plan. Its raw argument templates still contain captured handles.
Only explicit job objects are ready for layout testing. The helpers file ends
before the input converter. The final copy_exposure has no PxArgs and its job
stays separate because it runs after inference.

At 1280x720 to 1920x1080 the first frame has 20 launches. Seven helper layouts
validate, nine require descriptor mapping, and four convolution/pooling launches
have no match in the setup ENTRY map. The live Vulkan capture resolves those
passes and also selects native decoders. Never infer slot order from argument order.
The planner packs the existing weights for each network in a separate upload file.
The exporter compares FP16 bit-pattern counts per range, which checks value
preservation but cannot establish correct ordering. The generator still embeds
canonical weights. Weighted dispatches must use the matching upload layout.

## Native Vulkan library (2026-12-17)

The DLL has a second compressed Vulkan library in its resources, separate from
the appended network pack. The Windows HelixSR Desktop 3.4.1 installation and
the BC-250 Expedition 33 DLL have identical decompressed native libraries and
identical Model E weights. The BC-250 lacks the appended Vulkan network pack.

Run `python -B tools/helixsr/unpack_native_vk.py` on Windows, or pass the local
3.4.1 DLL path. The extractor verifies the native library digest and writes
222 SPIR-V modules and inventory.json under ignored artifacts/model-e/native.
Inventory payload sizes sum member data only. Check actual offsets, strides
and padding before using them for allocation.

The BC-250 native shader log identifies k6, conv3-k1, conv3-k2s and conv3-k3s
as candidates for the four unmapped encoder launches. All four and the
conv3-k3s-f32w_fp32 variant passed a local RX 7800 XT Vulkan pipeline creation
probe. The subsequent capture confirmed and executed all four encoder passes.
Do not feed the CUDA argument templates directly to these native shaders.

The three primary conv3 candidates use 17, 17 and 33 uniform descriptors
including arrays. ps5vk advertises 12 per stage. Its descriptor layout code
counts array elements, but PS5 shader indexing and hardware execution remain
unverified. The f32w variant uses one uniform descriptor and needs separate
resource mapping. The replay uses the captured primary variants.

## Plan

0. **Done**: collect artifacts + parse layout (this doc, `vk_summary.tsv`).
1. **Chain generator** `native/m3b3/fsr4/gen_helixsr_h.py` (model on `gen_f4_h.py`): input =
   `artifacts/model-e/spv/` + `helixsr_weights.bin` + a job table (kernel order, grid, binding roles);
   output = gitignored `helixsr_data.h` in the same table style as the F4 header. Each binding's role
   must name the actual resource (input colour/depth/motion/exposure, history buffers, scratch,
   weights...). The `*_split_meta` blobs belong to the speed build; the plain kernels don't need them.
2. **Runtime** `native/m3b3/fsr4/helixsr_f4.inc` (model on `fsr4_f4.inc`): per-frame block = PxArgs
   buffers per ring slot + one dispatch per kernel with the existing barrier scheme; start as a
   single fixed chain, then add size variants.
3. **Bring-up order**: on RADV (BC-250) or lavapipe first, if a host harness can run the SPIR-V;
   then on PS5 via `libpsbc`/payload. Suggested order: helpers (`luma_convert`, `reduce_sum`,
   `auto_exposure`, `clear_buffer`) -> `k4` (32 KB / 256 threads: the limit test) -> `k5` -> ... ->
   full chain -> numeric comparison with HelixSR's BC-250 output.
4. **Preset K** after Model E works. Status 2026-12-20: the whole K frame runs in plain Vulkan on the BC250, bit-exact with HelixSR in 480 varied frames, and all 33 stages compile with a PC build of the console compiler. 720p to 1440p is bit-exact too (480 frames); the output kernel changes with the scale (`SPV_OUT_SHAPE_22` at 2x, `_38` at 3x), and the layout, grids and window widths now come from each recording. Next: a K BYOF bundle for the ViceFX port. See `docs/helixsr/model-k-vulkan.md`.

### Open questions / risks

- Do 256-thread / 20–32 KB-shared kernels run on ps5vk? If not, can the kernels be re-scheduled
  (e.g. `_w64` variants, split-K builds, or rewriting the LDS layout)?
- Descriptor limits: up to 18 bindings in one set on ps5vk.
- `ComputeDerivativeGroupLinearKHR` and `Float64` support in ps5vk.
- Int64 is declared in every kernel — determine whether real 64-bit ops are used.
- Input side: HelixSR's model expects its own inputs (the `c8_*/m8_*/k8_*` converters, auto-exposure
  state, history); map game descriptors (colour/depth/motion/jitter) to HelixSR's model; see
  `artifacts/helixsr-3.4.1-setup/` recipes for parameter/meaning hints.
- Output side: how HelixSR's final image (and alpha) is written, vs FSR4's `F4e` alpha-keeping output.

## GPU measurements and file access

For the delayed test use `--bench` for staging and packaging. On PS5 the
worker runs one immediate sequence, waits 120 seconds after it finishes,
then runs a warm-up and ten measured sequences spaced by two-second pauses.
There is no game readiness signal. Keep the same scene and record whether
loading finished before warm-up. Desktop validation skips the sleeps.
Pipelines and allocations are reused. Each round repeats the reset frame
and four temporal frames. Run `python tools/helixsr/gpu_timings.py --bench
--ps5 LOG` on a single complete log. The tool requires 60 matching frame
checksums and excludes the first two rounds and every reset frame from the
steady-state statistics. The 40 samples are clustered in ten short bursts.
The immediate round also includes cold-start effects. Isolating mount
overhead requires comparable runs with and without the mount.

Use `--timers` with stage_ps5.py and package_test.py around the isolated test
build. Keep the entire bundle private. The ELF in `artifacts/ps5-timers/`
contains the five-frame input and checksums of the previous console output.
It skips external input, image dumps and history dumps. The normal log and
marker paths still depend on filesystem permissions. Diagnostics also go to
stderr, whose visibility in klog is unverified. No sandbox or mount changes.
Check the same build with normal logging first, then without ShadowMount+
if the title can start independently. Measure launch to playable separately.

Run `python tools/helixsr/gpu_timings.py --ps5 LOG` on one complete run.
The checker requires five matching output checksums and all 83 intervals.
GPU timestamps include barriers and instrumentation. Submit through queue
idle is measured separately. At 256x144 to 384x216, median GPU time for
frames 1 through 4 was 0.997 ms on Windows and 0.615 ms on BC-250.
On the base PS5 the delayed test completed all 12 rounds and all 60 output
checksums matched the prior PS5 baseline. Initial temporal means were
0.5208 ms GPU and 32.6003 ms submit through idle. After the pause and
warm-up, the 40 temporal frames averaged 0.5210 ms GPU (median 0.5214,
p95 0.5394) and 32.4718 ms submit through idle (median 30.1835, p95
46.9090). GPU means for 14 and 18 passes were 0.5086 and 0.5333 ms.
Waiting did not materially change the means in this run. The interval
outside GPU timestamps includes submission, scheduling and synchronization.
Game readiness and the independent
effect of ShadowMount+ were not measured.

The updated `--bench` build goes to `artifacts/ps5-split/helixsr-split.elf`.
It samples the host clock immediately after vkQueueSubmit and before
vkQueueWaitIdle. Logging happens after both calls. Use
`python tools/helixsr/gpu_timings.py --ps5 --bench --split LOG` to require
the split for every frame. The two durations must sum to the total within
one nanosecond of integer conversion and agree with the old microsecond log.
The synchronous path in driver/ps5vk_queue.c calls ps5vk_queue_run inside
submission. Submit duration can therefore include GPU completion waits.
GPU time overlaps the host interval and should not be added to it.

Run `python tools/helixsr/fsr4_timings.py LOG` on the existing F4 log.
At 1920x1080 to 2560x1440 the historical PS5 medians of continuous
15-second window averages were 2.225 ms for S3_stuq (42 windows) and
4.075 ms for P5h_q (2 windows). The latter sample is small. These are
in-game GPU block measurements at a different resolution from the replay.

## References

- `artifacts/reference/helixsr.log` — BC-250 HelixSR run: GPU 1002:13fe, network 1,903,872 B / 397
  shaders, timings.
- HelixSR: https://github.com/lonewolf0622/HelixSR (3.4.1).
- ViceFX: `README.md`, `docs/technical.md`, `BUILD.md`.

## BYOF console session, 2026-12-18

External Model E loaded at 1080p to 1440p on a base PS5 with 20 pipelines
and 177.5 MiB reported. Local artifacts/klog/pid140 contains the logs and
four real comparison frames with frame generation held and sharpening off.
No FSR4 chain or valid chain GPU timings were available in the comparison.

In scanout region x=[1860,2440), y=[1840,2130), 247 pixels had mean RGB
below 100 in the first HelixSR frame. Of those, 178 were below 150 under
1440p TAA, 148 under 1080p TAA and 181 in the second HelixSR frame.
The best matching integer offset was zero. Shared surface detail with
different contrast is plausible. Temporal artifacts need consecutive frames.

F4W locked MOTION despite two FSR3 selections. The separate ps5-vicefx
BYOF-only test build enables the existing live path and reserves the frame
store even when OFF. Hardware validation of switching is pending.

## Six-profile BYOF build, 2026-12-18

Local artifacts/byof-six contains the new ELF and six Windows Vulkan captures.
All combinations of 720p, 1080p and 1440p input with 1440p and 2160p output
passed the native parser. The six files in /data/helixsr were read back and
verified by SHA-256. The existing 1080p to 1440p pack matched the new capture.
Only that pair has prior live confirmation. Equal-size capture requests NGX
DLAA. Confirm that the game supplies the matching pass before claiming DLAA.

Selection now uses any installed profile, with help per output. Frame gen OFF
is published atomically before adaptive phase calculation. A saved 4K session
with upscaling enabled, Keep after restart ON and FG OFF skips store reservation.
ViceFX retains its 4K memory checks. Start at 1080p to 4K with FG off and check
the active chain, then test 1440p input. No change to exposure or jitter.

## PID 160 live 4K validation

All six bundle headers were detected. HX_4k1080 ran with SKIP TAA and 16
pipelines, using 303.2 MiB in a 336 MiB reservation. Two consecutive
15-second windows inserted 505/505 and 539/539 blocks. The eight-block
GPU samples averaged 5.97 and 5.95 ms, respectively. Real flip rates were
32.54 and 34.75 fps. See local artifacts/klog/pid160/ps5-fsr4-f4.txt.

FG was requested at startup but never built. With 558 MiB free, 336+178
would leave 44 MiB. The fallback 210+296 would leave 52 MiB. Both miss
the 80 MiB reserve. The runtime restored the 4K pool. This session cannot
validate live FG switching. Review 1440p-only compact store selection next.

## Profile switching and initialization test

Local artifacts/klog/switches shows all six profiles inserted, including
native 1440p. A 720p to 1440p interval had 660/660 insertions, no history
reset, 2.75 ms GPU over eight samples and 42.49 real fps. A key miss alone
does not identify the phase. The byof-phase build retries phase zero with
the same sequence and descriptors until CPU insertion. It logs retries
from the worker. The DLL traces clear both 1x1 images to zero. No exposure
or MV change was made. The jitter row replaces unavailable FG comparison.

Local arena replay at 1080p to 4K compared five RGBA16 output frames against
the DLL. Placing exposure buffers in 19 failed frame 2, placing 25/27/29/31
in 19 failed frame 1 (zero-based). Putting 15 and 17 in separate ranges of
21 and sharing 110/112/122 saved 19.82 MiB and matched all five frames.
Adding 25/29/31 to 19 broke parity. No reuse enabled on console. Validate
nonconstant inputs, history, other profiles and GPU barriers separately.

## Private F8 comparison build

The previous phase test logged nine first insertions, all with zero retries.
At 720p to 1440p the tester preferred BOTH FLIPPED. This does not rule out
other sources of temporal instability. See artifacts/klog/phase-test.

Local only, artifacts/f8-compare/vicefx-f8-helixsr-compare.elf (94105228).
This uses the public fork's combined configuration and original local F8
graphics tables via tools/helixsr/f8_tables.py. All 65 chain shaders and
87 weight blobs matched in the ELF. The exposure, history and sharpening
helpers were compiled from fork source. HelixSR uses the six external packs.
Do not publish this comparison binary or generated headers. The large module
uses ViceFX late loading. Standard combined FG behavior applies here.

With HELIXSR E selected at 720p to 1440p, use Capture comparison and hold the
camera still. The combined build takes the selected frame, GAME TAA, FSR4-SOLIZ
(Lite), FSR4 (Full) and the selected frame again. It skips unavailable pairs,
holds generation and disables sharpening and grading during capture. The
second HelixSR shot checks scene drift and repeatability. A static set cannot
establish flicker. Repeat under slow camera movement for temporal inspection.
Host menu, picker, parser and fixed-size capture order tests passed. Console
results pending.

## F8 comparison, PID 202, 2026-12-18

Local evidence in artifacts/klog/compare-crash and byof-20261218-141026.log
(lines 21580 onward). The original listener caught up after a gap. Three
sets completed with 5/5 images each. The manifests show SKIP=0, FG off.
Use compare.html in that folder to inspect synchronized full-size crops.

| UTC set | Input to 1440p | HelixSR first / repeat ms | SOLIZ Lite ms | Full ms |
| --- | --- | --- | --- | --- |
| 193744 | 1080p | 3.02 / 3.04 | 2.31 | 4.23 |
| 193906 | 720p | 2.85 / 2.83 | 2.29 | 4.14 |
| 193958 | 720p | 2.83 / 2.85 | 2.29 | 4.10 |

19:40:46 UTC F4 log ends after the 4K gate opened with 135 MiB free,
134 MiB largest aligned block. Last live chain HX_1440p. Capture staging
was freed. At 19:40:47 the worker reported reset request 5 from 720/1440
to 720/2160 with no matching reset completion logged. No HX_4k720 READY
or phase-zero insertion logged in this session. At 19:40:48 the console
recorded SIGBUS, general protection fault, PID 202, thread 102332, instruction
inside eboot.bin. The December 17 SIGSEGV file is unrelated. The memory
figures alone do not establish exhaustion or fragmentation. A previous
session reached 720/2160 from 1440/2160. Isolate the output transition
with GAME TAA first, then change the input at fixed output before selecting
HelixSR. No forced crash reproduction or memory guard changes.

## 2026-12-18 ? 720p to 1440p stability experiment

The target is shadow stippling and shimmer during slow camera movement.
A still comparison cannot establish temporal stability or identify the cause.

The PC Vulkan Model E reference moved a checkerboard three input pixels left
per frame with a current-to-previous vector of (+3, 0). Over three transitions
the mean absolute red-channel residual after alignment was about 0.00595 at
MV scale +1, 0.03845 at +0.5 and 0.29847 at -1. This checks horizontal motion
on this fixture only. Pre-exposure 0.25, 1 and 2 produced identical results
with automatic exposure here. Keep existing motion and exposure constants
and the previously preferred BOTH FLIPPED jitter for this comparison.

The standalone ps5-vicefx BYOF build with G6_HX_STABILITY=1 adds a spatial
input pass only for 1280x720 to 2560x1440. It preserves alpha and rejects
high contrast or chroma differences. Opposing neighbours must agree that
the center is a local peak or trough. Changing strength requests a history
reset. OFF still copies through RGBA16F. Allow 7.03 MiB for that image
(8 MiB budget increase for the pair) and one dispatch in all three modes.
Weights and .hxbin files remain unchanged. Other pairs bypass the pass.

PC test with a CPU implementation of the filter followed by the real
HelixSR Vulkan DLL, with deterministic +/-10% varying dither on a translated
13 by 9 checker, four frames before reset, 64-pixel interior crop.
The last column uses a separate clean pattern of alternating two-input-pixel
vertical stripes at intensities 0.18 and 0.22.

| Mode | Aligned frame MAE | MAE vs clean output | Stripe standard deviation |
| --- | ---: | ---: | ---: |
| OFF | 0.011232 | 0.020352 | 0.019564 |
| LIGHT (0.45) | 0.009794 | 0.016809 | 0.019564 |
| STRONG (0.85) | 0.009044 | 0.015208 | 0.019564 |

The earlier filter without the opposing-neighbour check reduced stripe
contrast by 23% and 43%. Use the revised stability-pair build. The new
stripe test matched OFF exactly in the sampled channel. Single-pixel detail
and moving foliage may still soften. These are synthetic PC measurements.
PS5 image quality, GPU cost, and actual game motion alignment remain open.

For the console test use the existing 720p to 1440p pack, Frame Gen OFF
and fixed Game TAA settings. In Upscaling select HELIXSR E. HelixSR stability
temporarily occupies the FG capture or jitter row. Compare OFF, LIGHT,
STRONG and OFF again, closing the menu and waiting for history to settle.
Record a stationary view and the same slow pan over lit skin, shaded steps
and foliage. Check the F4 log for pipeline readiness and insertion failures.

## 2026-12-18 ? external F8 comparison build

Use `bash tools/helixsr/build_external_f8.sh` in WSL with the local sibling
ps5-vicefx checkout and private F8 reference. Keep both FSR4 families in
future comparison builds. The previous standalone stability test omitted them.
Output lives under ignored `artifacts/external-f8-heap/`. Only the ELF is launched.
Use the [Wave32 packages](wave-e.md) for Model E. Keep the old files for fallback.
Keep the two local fsr4-f8-lite.f4bin and
fsr4-f8-full.f4bin files in /data/helixsr/ before launch. Never distribute packs.

Each F8 family file covers 12 resolution pairs. The matching ELF pins the
offsets and expected lengths. A 32-byte little-endian F4PS5B01 header carries
version, family, body length and FNV-1a 64 checksum. Header checks gate menu
availability. Full validation runs on selection before compiling shaders.
FNV detects corruption and does not authenticate downloads. Use trusted local
packs only. Temporary CPU storage is released after upload or chain teardown.
Shared ViceFX exposure, history and RCAS passes remain in the ELF.

All 65 F8 model shaders and 87 weight blobs matched the private reference and
were absent from the ELF. Both uploaded files passed SHA-256 readback.
Host tests covered bad checksum, truncation, absence, offset bounds, fixed
1440p to 2160p comparison order and restore, menu and existing bundle tests.
Live PS5 validation remains pending. Start on HELIXSR E, FG off, and capture
upscalers at fixed 1440p to 2160p. Expect HelixSR, Game TAA, Lite, Full and
HelixSR again when all fit. Check the manifest for actual chain names and
timings, and the F4 log for verified external loads.

The reported black dots are specific to 4K output, including 1440p input.
The 720p to 1440p filter is inactive here. Retrieved 14 images from 211557,
211653 and 211805. The first set used 1440p reconstruction in a 4K surface.
The last two used 2160p reconstruction. No FSR4 shots and no valid HelixSR
chain timings were recorded in these manifests. A four-neighbour dark pixel
screen found at most two isolated candidates per 4K HelixSR shot away from
the border. Larger dark regions include texture detail. Cause remains open.

## 2026-12-18 ? reset 19 and nighttime lighting

The tester also observed dark stippling at 720p to 1440p at night near a
light source. OFF looked best, LIGHT less objectionable than STRONG.
The 4K profiles bypass that experimental pass. The external comparison
build omits the filter entirely. Keep lighting and camera position fixed
and compare the same input/output pair before tuning the model.

The 21:25:39 worker, F4 and signal logs came from the standalone stability
build (HX stability ready, no FSR4 external probes). Capture 212534 requested
Game TAA at launch render after HelixSR 720p to 1440p. The worker logged
reset 19 completed, 2560x1440 to 2560x1440, and then stopped. Signal 11
was recorded in the same second. No symbolized fault or failed allocation
establishes causation.

After chain teardown the Vulkan allocator returned to 38.1 MiB across ten
allocations, or 70.0 MiB across eleven with 31.9 MiB capture staging. Free
direct memory fell from 202.6 to 138.6 MiB when the module heap grew from
three to four chunks and left 61.4 MiB unused at the end. It then held
steady across multiple switches. This supports retained heap capacity.
Other leaks and resource lifetime errors are still possible.

The private external build script now outputs artifacts/external-f8-heap.
For a fourth ordinary chunk with requests up to 16 MiB and at most page
alignment it reserves 16 instead of 64 MiB. Later growth, large requests
and hold mode retain their own policy. Potential saving is 48 MiB until
further growth. Host reuse, hold and fourth-chunk tests passed. F8 packs
were unchanged. The combined fixed-resolution comparison avoids the
automatic render reset in the last session. Manual changes still reset
game resources. Verify on console before claiming a crash fix.

## 2026-12-18 ? nighttime external comparison

The combined build loaded the F8 packs and HelixSR. All 15 shots completed
with zero capture failures. Each set used fixed 1280x720 input, SDR, no FG,
120 settling frames and sharpness and color overrides off. The SKIP setting
was active for neural upscalers. The 3840x2160 display surface is distinct
from the reconstruction output. The most recent chain switches held at
201.4 MiB free with four module heap chunks. No crash was reported this run.

| Capture | Scene and output | Lite ms | Full ms | HelixSR ms |
| --- | --- | ---: | ---: | ---: |
| 213338 | Street 1440p | 2.23 | 4.11 | 2.77 |
| 213605 | Pier 1440p | 2.20 / 2.21 | 4.08 | 2.75 |
| 213758 | Pier 2160p | 4.67 | 8.75 | 5.77 / 5.87 |

The lit pier ground shows rows of dark multi-pixel marks on HelixSR,
including both 2160p shots. Count display pixels whose channel mean is
below half the mean in a centered 25 by 25 window. Use the same 306 by
250 crop at (1874,1300) in each pier image, decoding the raw tiled surface
first with the mapping from native/tools/detile_frames.py.

| Output | TAA | Lite | Full | HelixSR |
| --- | ---: | ---: | ---: | ---: |
| 1440p | 0 | 35 / 0 | 2 | 207 |
| 2160p | 0 | 28 | 23 | 398 / 277 |

These are pixels, not defect counts. Real texture, moving shadows and
sequential captures affect the metric. The darker street crop was much
less discriminating. No inference about invalid floating point values can
be made from these SDR captures. Test RUN at the same lamp before changing
exposure or history logic. Keep local images and the interactive night.html
under ignored artifacts/night-run.

### Native TAA RUN follow-up

Capture 214349 completed all five 720p to 2160p shots with skip=0.
HelixSR measured 5.77 and 5.73 ms and native TAA added 3.23 and 3.24 ms.
The marks persisted in both HelixSR shots. Skipping TAA is not necessary
to reproduce the problem. A shadow entered the bottom of the ROI, so for
this follow-up use only the top 150 rows of the same 306-pixel-wide crop.
At the same half-local-mean threshold the two HelixSR shots counted 210
and 57 dark pixels. All three controls counted zero there. Scene and
lighting drift preclude a direct estimate of RUN versus SKIP severity.
Next useful diagnostic is aligned linear color before reconstruction and
immediately after the HelixSR output pass, with depth and motion recorded
for the same area. The display captures alone cannot isolate the stage.

### One-frame HDR probe, 720p to 2160p only

The ordinary external ELF cannot capture linear color. The private diagnostic
build uses tools/helixsr/build_hdr_probe.sh and stage_probe.py in an isolated
staging tree. The default overlay is the local snapshot under
artifacts/hdr-probe/base. HX_SOURCE can point to another matching source tree.
Both F8 families and external HelixSR packs remain available. The GPU probe
requires the exact tested 720p to 2160p Model E image IDs and formats.

Select HELIXSR E and wait for the lamp view. Do not switch chains or use
comparison during the dump. After HX probe ready, create /data/helixsr/hdr.request
on the console. Presence rising from absent to present requests a single
future command block. Remove the request after acknowledgement and allow
polling to observe absence before another request. Wait for HX probe saved
11804736/11804736 in the F4 log before pulling /data/helixsr/hdr-SEQ.hxp.
The reader tools/helixsr/hdr_probe.py validates length and both pass markers
before writing NPZ. Keep all captures private.

Pre-pass samples color, depth and motion at input (544,384), size 256x144,
and copies the 8192-byte uniform block. Post-pass reads the raw output,
engine color and updated history at (1632,1152), size 768x432. Both read
images 35 and 36 as RG16F. Check the sampled values before assigning units
or assuming a gain convention. Inputs and outputs are shader-visible values,
not byte copies of tiled physical memory. The dump excludes prior recurrent
state, the rest of the frame and the final tonemapped image. It cannot by
itself reproduce temporal output bit for bit. Probe memory is restricted to
the existing reservation. Keeping the probe allocated can reduce room for
comparison staging. Hardware validation is pending.

## 2026-12-18 ? desktop outlier probe (Model E reference)

`reference.cpp --continuous --outlier <fp16 hex>` puts the given value into
80 isolated input pixels (every 24 px in x and 18 px in y from (16,10)) and
runs the real HelixSR DLL on this PC. Runs live under ignored
artifacts/outlier-probe/, one folder per value, against an unmodified base.
"Dark" is output luminance below half the base within 6 px of an outlier.

| Input value | Result over five frames |
| --- | --- |
| 16 to 16384 | no dark pixels, mean within 2 % |
| 32768 | no dark pixels; mean x6.2 on reset frames (exposure) |
| 65504 | mean x80 to x148 (exposure blown) |
| +Inf | one dark pixel per outlier (70 total), only near it |
| NaN | the whole frame black (auto exposure poisoned) |
| -1, -0.5 | 280 to 600 dark pixels, about 4 to 7 per outlier, growing with history |
| -6e-8 (denormal) | 36 to 112 dark pixels, local only |

Even a tiny negative input pixel makes local dark multi-pixel marks, the
same signature as the night captures. Bright positive values do not. The
game's colour input is format 71 (16_16_16_16_FLOAT, driver/ps5vk_image.c),
so it can hold negatives. FSR4 tolerates them, and HelixSR's front end does
not sanitize. Not yet confirmed on console: count negative, Inf and NaN
pixels in the live input, then compare with a max(c, 0) / NaN -> 0 /
min(c, 16384) pre-pass for every HX pair.

### Zero control for the desktop outlier probe

Correction to the preliminary interpretation above. The 256x144 loop
injects 10 by 7 = 70 pixels. Replacing a lit pixel with zero also produces
multi-pixel dark marks. At that size the outputs for zero and the smallest
negative FP16 subnormal were byte-identical over all five frames.

Repeated with the same executable and DLL, --continuous --4k720 --mvlo,
2,067 grid sites per frame. Compare each output to the unmodified sequence
at matching frame index. Count Rec.709 luma below half of baseline within
six output pixels of projected site centers. These counts sum five frames
and include a final reset. They describe a synthetic grid, not the game.

| RGB replacement | Dark pixel samples |
| --- | ---: |
| 0 | 68,291 |
| -2^-24 | 68,278 |
| -1 | 275,814 |

At 4K the tiny-negative run differs in bits from zero but has essentially
the same dark count. Clamping -1 to zero reduces this metric by 75% on
this pattern. The sign of a near-zero value does not explain the effect.
The input grid also replaces all three channels together. Real HDR samples
may have only one negative channel. Before changing input values, run the
existing diagnostic and tools/helixsr/hdr_spots.py on its .hxp. It reports
input pixels, dark output pixels near each mask and total output area near
the mask for context. The 3x projection allows one input pixel of tolerance
and does not align history across frames. Preserve alpha and finite positive
values in a future negative-only A/B. Local reproduction script is
artifacts/sign-control/check.py from the repository root.

## 2026-12-18 ? PS5 HDR probe results at the lamp

Validated six complete GPU captures, sequences 3273, 3808, 4644, 5632,
6088 and 6566. Each includes 256x144 input samples. All 221,184 input
pixels had strictly positive finite RGB. Negative-only clamping and
nonfinite replacement would change zero RGB samples here.

Frames 5632 and 6088 include a lit patch of ground. Inspect relative
linear Rec.709 luminance in the same 198x69 area at (162,144) inside the
probe output. Use a 9x9 input and 25x25 output mean. Dark means below
half the local mean. Map by 3x scale with one input pixel of tolerance
in each axis. This is approximate and ignores jitter.

| Sequence | Dark inputs | Dark output pixels | Near a dark input | Area covered by tolerance |
| --- | ---: | ---: | ---: | ---: |
| 5632 | 46 | 181 | 176 (97.2%) | 17.9% |
| 6088 | 35 | 136 | 131 (96.3%) | 14.1% |

No negative or nonfinite RGB in the intermediate, history or result for
these two captures. Depth at interior dark samples was locally smooth.
Motion magnitude was below 0.002 pixels at the 95th percentile for dark
samples. Exposure 35.x remained 354 and 354.5 respectively within each
frame. The dark samples already exist in game color. Their source could
be lighting, texture or shadow sampling. Check temporal persistence before
choosing a filter. These are separate frames, not a contiguous sequence.
Private evidence and reproducible analysis are under artifacts/hdr-probe/live,
including compare_lamp.py and lamp.html. Run the script from the repo root.

### Sanitize and count build

`bash tools/helixsr/build_hdr_sanitize.sh` (WSL) stacks the HDR probe
(stage_probe.py) and the input pass (stage_sanitize.py, hx_sanitize.comp,
hx_sanitize.inc) on the external F8 build. Output: ignored
artifacts/hdr-sanitize/vicefx-hdr-sanitize.elf. The F8 packs are unchanged.
The pass covers 1280x720 input only. For those pairs HelixSR reads a copy
of the game colour, and the chain budget grows by 8 MiB. The pass counts
pixels with a negative channel, -0, NaN or Inf and the luma-negative
pixels. It logs per-frame averages every 600 frames and at each switch,
split by the mode the GPU really used. The clamp is OFF by default, and
the copy is then bit-exact. With /data/helixsr/sanitize.on present,
negative channels (including -0 and -Inf) become 0. Alpha, NaN and +Inf
are never changed. Use the `HX sanitize` log lines with hdr.request
snapshots at the same lamp, OFF first.

### Steady camera follow-up

Sequences 9867, 10269 and 10613 show the same illuminated ground. A nearby
rock matches at zero whole-pixel displacement in a +/-4 pixel search. In
the lit input region x=45..134, y=38..65 the 95th percentile motion magnitude
was below 0.0016 render pixels in each sample. This checks the sampled views,
not movement between them. All input RGB channels were positive and finite.

Using the same relative luminance test, 648/649, 910/918 and 689/689 dark
output samples were within one input pixel of a dark input. The corresponding
neighborhoods covered 36.5%, 38.1% and 34.0% of the output region. Of 385
input locations that tested dark at least once, 34 were dark all three times.
Frames were hundreds of blocks apart. Jitter, lighting and real texture can
all affect this comparison. The diagnostic UBO copy contained nonzero data
only in the first 16 bytes, so exact jitter cannot be recovered from it.
The status log reports nonzero jitter. Check the probe readback independently
before interpreting those zeros. Reproduce from repo root with the local
artifacts/hdr-probe/live/steady.py script.

### Probe UBO readback and history check

The probe's UBO copy is truncated. In all ten lamp captures only the first
16 bytes are nonzero, and they equal the first 16 bytes of the plan 1 or
plan 2 template (alternating as expected). The remaining 8176 bytes read
back as zero, so jitter, previous jitter and reset cannot be read from
these snapshots. The F4 log for the same session shows history resets 0
in every 15 s window and changing UBO jitter (for example +0.44 +0.10,
-0.27 +0.09, -0.48 +0.22). Per-frame resets are therefore excluded. Log
the jitter, previous jitter and reset on the CPU in hx_byof_patch_ubo
instead of reading them back on the GPU.

Same dark rule as hdr_spots.py over the whole 768x432 output crop of the
steady captures. Image 37 dark pixels are always a subset of the result's.

| Capture | Result dark | Image 37 dark | Image 34 dark (shared) |
| --- | ---: | ---: | ---: |
| 9867 | 5734 | 1632 | 6271 (4069) |
| 10269 | 7585 | 2766 | 7468 (5840) |
| 10613 | 7596 | 2574 | 7355 (6197) |

Image 37 holds about a third of the result's dark pixels. That fits the
speckles entering through the current-frame path, not the accumulated
state. The roles of images 34 and 37 are labels from the probe and are
unverified.

### Jitter log and despeckle build (0888a9c2)

Same script and output (artifacts/hdr-sanitize/vicefx-hdr-sanitize.elf),
now with two additions. hx_jitter.inc records what the CPU writes into
HelixSR's UBO for 256 consecutive frames: the game's raw jitter, the jitter
written, the previous jitter, reset, gap and phase. It records once 600
HelixSR frames after start and again on each new /data/helixsr/jitter.request.
f4_poll prints an `HX jitter summary` line plus 64 detail lines. The summary
has resets, gaps, frames whose previous jitter is not the last frame's
jitter, distinct pairs, the repeat period and mean and range.

hx_sanitize.comp can also replace isolated dark samples. A sample qualifies
when its luminance is below half of its second-darkest neighbour.
/data/helixsr/despeckle.on replaces it with the mean of the neighbours at
least that bright. /data/helixsr/despeckle-strong.on uses the third-darkest
neighbour instead, which allows two-sample clusters but can touch thin dark
lines. The count is logged in every mode. Offline, on the 720p input of the
steady captures 9867 and 10613 (dark reference: below half the 9x9 mean):

| Rule | Lamp specks caught | Flagged away from reference dark (whole crop) |
| --- | ---: | ---: |
| despeckle | 112/196, 90/185 | 8, 7 |
| strong | 162/196, 145/185 | 11, 17 |

Both looser thresholds tried (0.6 and 0.7 of the second-darkest
neighbour) flagged 4 to 15 times more pixels away from the reference.

### Live sanitize baseline, 720p to 4K

The first 256 CPU jitter records (600 through 855) have zero resets,
gaps or previous-jitter mismatches. The logger tests periods up to 64.
The printed pairs repeat at lag 72, with 184 of 184 overlapping pairs
matching at four decimals. This verifies continuity in those CPU records,
not shader sampling alignment. Five 600-frame OFF windows reported zero
negatives, NaNs and infinities and averaged 4435.3 isolated dark candidates
per 1280x720 frame. These are input samples across the whole scene, not
visible defect counts. Strong and regular mode counts use different
thresholds. Compare output at fixed settings. Snapshot of the baseline log
is local in artifacts/hdr-sanitize/check/f4.txt.

### Live FTP comparison, console date 2026-12-19

Fixed 720p to 4K, Game TAA RUN, FG off. Each five-shot comparison completed
with zero failures. The selected mode was held through the entire capture.
First and last shots are HelixSR. Count pixels below half the local 25x25
mean RGB intensity in a 576x128 display crop starting at (1776,784).

| Capture | Mode | Dark pixels | HelixSR GPU ms |
| --- | --- | --- | --- |
| 011503 | OFF | 116 / 238 | 5.83 / 5.80 |
| 011556 | Regular | 0 / 0 | 5.81 / 5.78 |
| 011649 | Strong | 0 / 0 | 5.80 / 5.80 |

At 65% of local intensity counts were 241/403, 9/0 and 0/0 respectively.
Sequential captures vary with lighting. Both filters suppressed the severe
spots here. Prefer regular until thin detail is checked. The OFF build also
runs the counting pass so these timings cannot establish its absolute cost.
Local evidence in artifacts/hdr-sanitize/check/comparison.html and compare.py.

### Residual spots outside the original crop, 012226

Five shots completed, 720p to 4K with STRONG on both HelixSR shots.
In display coordinates (1980,1320), 150x46 pixels in partial shadow
excluding the prominent rock, counts below half the 25x25 local mean RGB
were 51 and 58 for HelixSR, 0 for TAA, 2 for Lite and 2 for Full.
At (1900,785), 310x90 inside the bright patch, all five scored zero.
These regions were selected by visual inspection and the shots are
sequential. This confirms residual dark contrast outside the previous ROI.
The shaded region needs its own aligned HDR sample before attributing
these marks to the same input mechanism. Keep both regions as checks.
Local report and measure.py in artifacts/hdr-sanitize/check/20261219-012226.

### ps5ctl: driving the console from the PC

`tools/helixsr/ps5ctl.py` (stdlib Python) drives the test loop through the
ELF loader (9021), ftpsrv (2121) and klog (3232). No screen capture: logs,
switches, snapshots and comparison sets are files on the console. The host
comes from `native/tools/local.json` (ignored) or `PS5_HOST`.
`wsl bash tools/helixsr/build_gamectl.sh` builds `gameclose.elf` and
`gamelaunch.elf` from `native/patch/gamectl.c` into ignored `artifacts/ps5ctl/`.

| Command | Does |
| --- | --- |
| `status` | ports, status line, switches on, newest snapshot |
| `cycle ELF` | close game, send payload, launch while it waits, wait for `module start` in the F4 log |
| `close`, `launch`, `send ELF` | the single steps |
| `upscaler helixsr --render 720 --out 4k` | sets the menu's switches plus `upscale-keep` |
| `on/off/pulse NAME` | `x.on` → `/data/helixsr/x.on`; bare word → `/data/ps5-fg-<word>` folder |
| `log f4 --new --grep RE`, `wait f4 --until RE` | read only new lines; wait for a new matching line |
| `snapshot`, `compare` | HDR probe file, or the menu's comparison set, downloaded |
| `pad enable`, `pad press 4000 200` | controller through padhook.inc (needs `/data/ps5-fg-testpad` at module start) |

Lessons from the first runs (2026-12-18): the payload waits up to 120 s for a
launch and prints every 8 s, so the launch must not wait for its output to go
quiet. The loader sometimes drops gameclose's last lines, so `close` asks again.
Git Bash rewrites `/data/...` arguments; ps5ctl undoes it.

### Forced night retest 014554

Tester toggles VI Patches > Time of Day between 3 and 4 to restore night.
Confirm the lamp and night visually. Keep the camera from entering idle
rotation throughout the 40 s comparison. STRONG stayed active. New viewpoint,
720p to 4K, TAA RUN, FG off. Discarded the fifth frame after camera rotation.
For HelixSR / TAA / Lite / Full respectively the half-local-mean counts were
720 / 181 / 627 / 325 in direct light (1800,1440,480,282), then
1323 / 797 / 1544 / 1136 in partial shadow (2868,1704,600,282).
Far ground (1680,978,880,198) gave 311 / 229 / 463 / 651.
Texture and foliage affect counts. Residual speckles persist and the
previous zero count does not generalize. No OFF control at this viewpoint.
Local report in artifacts/hdr-sanitize/check/20261219-014554/areas.html.

The tester reports periodic jumps prevent idle camera rotation. Jump
between shots where possible. Check framing on every capture because
the jump itself can introduce motion.

### Exposure ceiling test, console date 2026-12-19

Base PS5, 720p to 4K, sanitize build bdeaf20f, despeckle off. The remote
comparison trigger responds to a rising edge. Clear it with
`ps5ctl.py off compare-go` after F4k reports armed, before the next set.
Check for an actual F4k done line with the new timestamp.

The local 4K/720 bundle recalculates current exposure in phases 0 and 2
using the same pipeline and image. Phase 1 reuses that image. The hook
matches the pipeline on every dispatch, so both writes are covered before
network, output and history copy reads. The shader preserves y (zero in
the sampled log summaries). CAP 64 lowered 297/297 samples in a preliminary
window with mean input 175.83. This verifies intervention only.

Both OFF sets had lighting drift. Mean relative luminance estimates use
inverse sRGB on the SDR capture and Rec.709 coefficients, not scene HDR.
Set 021740 rose from 0.06919 to 0.08160 between HelixSR 00 and 04, with
local motion. Keep it separate from the darker 022055 set. In 022055,
00 / TAA / Full / 04 measured 0.04347 / 0.04509 / 0.03487 / 0.03615.
Reject 04 as a repeat and Full as a brightness-matched control.
In the 014554 direct-light rectangle, compact dark features in 00 had
median area 14 pixels and median peak contrast 51%, vs 11.5 and 47% for
TAA and 5 and 47% for Full. In the partial-shadow rectangle those pairs
were 7/51%, 10/46% and 9/47%. These are descriptive only. The local
measurement selects four-connected components of 3 to 100 pixels, up to
13 pixels wide and high, over 35% below a 25x25 mean of at least 15/255.
It includes real texture. Files stay local in artifacts/ps5ctl/compare.

CAP 64 set 022300 completed all five steps. The windows bracketing the
capture reported 297/297 and 109/109 reductions, mean uncapped exposure
182.52 and 183.38, no late reads. These are window summaries, not exact
shot exposures. Relative luminance for 00 / TAA / Full / 04 was
0.04267 / 0.04317 / 0.04422 / 0.03943. Reject TAA (far ground shifted
32 pixels vertically), Full in direct light (poor local correlation
0.52) and 04 (local motion and 7.6% global luminance loss). Full in
partial shadow gave 7 pixels / 47% vs 9 / 51% on 00, but local mean
rose from 19.46 to 22.34. In direct light 00 gave 13 pixels / 52%.

Across OFF and CAP 64 first shots, global luminance fell 1.8%, the
shadow mean fell 16% and that patch shifted about 15 pixels horizontally
and 9 vertically by peak cross-correlation. No reliable partial improvement
in spot size and contrast. Reject the pair for causal inference. The
far-ground 99th percentile gradient fell from 11.54 to 8.63 in a 600x282
crop at (1680,978). Lighting and movement confound edge detail. Grass and
wire preservation remain unverified. A local review sheet is available
at artifacts/ps5ctl/compare/local-review.png. No CAP 32 run. Restored
OFF (0/300 lowered), trigger cleared. For a repeat, hold time of day
fixed and keep jumps outside the actual grabs. A synchronized input and
output sample would distinguish dark input detail from reconstruction.

### Reconstruction, game output and presentation (console date 2026-12-19)

F4v records the displayed surface. Its dimensions alone cannot identify
the reconstruction resolution. These SDR shots all have a 3840x2160
display buffer (2176 allocated rows), FG off and Sharpness and Color off.

| Local set | Render → HX output / game TAA target | Native TAA during HX |
| --- | --- | --- |
| 213605 pier | 1280x720 → 2560x1440 | SKIP, 0.00 ms |
| 213758 pier | 1280x720 → 3840x2160 | SKIP, 0.00 ms |
| 214349 pier | 1280x720 → 3840x2160 | RUN, 3.23 and 3.24 ms |
| 022055 / 022300 | 1280x720 → 3840x2160 | RUN, 2.31 to 3.11 ms |
| 023019 and 023109–023115 | 2560x1440 → 2560x1440 | SKIP, 0.00 ms |

In the last session the first SKIP patching message follows 022300 and
precedes native AA. Two windows around the series skipped 986 and 806
dispatch packets in 493 and 403 frames, with zero refusals. F4k reads
the skip flag for its manifest. Its Sharpness and Color overrides do not
set that flag. The log establishes the order, not who changed the switch.
Marks were already present on the pier with both policies.

The F4m native AA key records separate colour and TAA output images and
matching depth and motion dimensions, all 2560x1440. HX writes directly
to that TAA target. In the adjacent ViceFX source, upscale_live.inc sets
the game's render and post-chain scales separately. At 1440p the latter
is 2/3. The game buffer supplied to the presentation copy is already 4K.
This bounds the additional scaling to the game path after HX and before
the copy. The final filter, per-pass viewports and any in-game sharpening
are unobserved. No evidence here of a second HX dispatch at display size.

For 022055 and 022300 the actual switches selected HX_4k720, native TAA,
S3_stu4u Lite (marked untrained at 3x) and P5h_4u Full, with 120 settling
frames per shot. The F4 recorder maps the same game colour, depth,
render-resolution motion and destination roles. The HX diagnostic path
copies colour through the sanitize shader even with correction switches
off. No paired readback proves equality of the inputs across shots.
The optional stability filter only covers 720→1440. Both families use
the selected jitter sign. FSR passes motion scale divided by render size,
HX uses the captured pixel-unit plan. FSR can bridge short history gaps
and rescale history with exposure. HX resets on gaps, phase zero, build
or jitter mode changes and patches previous jitter separately. Bundle
descriptors show image 34 written by the front end and read by the output
pass. Image 37 is written alongside output and sampled on the next pass
through the network. Images 38/39 alternate. The output pass also reads
current colour directly. This resolves the earlier tentative image roles.

### Spatial checks and sparse native AA sequence

Local scripts and tables are in ignored artifacts/ps5ctl. No image was
sent to a vision service. The following are numerical measures only.
In align.py, match 120x94 tiles to 00 by blurred luminance correlation
≥0.88, displacement ≤4 pixels per axis and mean change ≤5%. Remove a
six-pixel border. Use the compact feature rule above, excluding edge
peaks and crowded surroundings. The shoulder is median relative darkness
at radius 2 to <4 pixels divided by peak darkness. A higher shoulder
means the dip extends farther from the centre. This is a shape proxy.

* 022055 partial shadow, 11 matched TAA tiles. HX / TAA median area
  7 / 10.5 pixels, peak 51 / 47%, shoulder 0.31 / 0.49. HX dips were
  narrower with steeper falloff. The median tile p95 gradient was
  12.5 / 9.3 display levels per pixel.
* 022300 light, five matched Lite tiles. HX / Lite medians were 17 / 4
  pixels and 62 / 47% peak (8 / 2 features). Two matched Full tiles
  yielded 19 / 6 pixels and 64 / 56% (3 / 1 features). These small
  subsets cannot establish whole-frame rankings. Matched upper tiles
  had p95 gradients of 7.54 HX, 6.72 Lite and 7.94 Full. Actual grass
  and wire identities, continuity and perceived blur remain unverified.
* On the earlier pier, using the top 306x150 rectangle from 214349,
  HX compact feature areas were 12 pixels at 1440p and 11 / 22 at 4K
  SKIP, with median peaks 55% and 44 / 56%. The two 4K RUN frames
  yielded 16.5 / 17 pixels and 58 / 60%. Lighting and shadow drift
  prevent a causal scale comparison. Frame 58808 at 23:30:19 BRT did
  not align with 022055 (correlation below 0.30 in both ground crops).

F4v shot-real then saved frames 60417, 60450, 60482, 60515, 60547 and
60580, roughly one second apart at ~32 fps. No repeated frame IDs.
The HX_1440aa windows show BOTH FLIPPED jitter and zero history resets.
In the bright patch (1950,1480,360,240) and the dimmer lower-right patch
(2868,1704,600,282), blurred cross-correlation peaked at zero integer
shift above 0.99. The second patch is a brightness proxy for partial
shadow in this new view. Mean display levels varied 185.5–201.1 and
47.6–58.4. Divide residuals from an 11x11 local mean by that mean.
Exclude strong gradients, near-black and saturated areas and require
local mean agreement within 5%. Pairs 60417/60547 and 60450/60482 retain
73% and 94–95% of the respective crops. Their p95 absolute residual
changes were 2.52% and 1.12% in light, 5.23% and 2.94% in the dimmer
patch. Across six frames the median temporal standard deviations on the
low-gradient mask were 0.74% and 1.87%, versus 4.24% and 11.47% median
absolute persistent detail. Spatial texture dominates these samples.
They cannot resolve fast shimmer or establish the absence of visible
spots. A short sequence of consecutive game frames is needed for that.

### Model E desktop controls and provenance

The local Steam Expedition 33 installation had NVIDIA DLSS 310.2.1.0. No
HelixSR or OptiScaler was located in that installation. The isolated Vulkan
reference used here is HelixSR 3.4.1. Its DLL contains the exact local
Model E weights and kernel pack. The setup manifest maps the NVIDIA source
hash to 310.7.0. The full hash of the local 720 to 2160 bundle matches
the original six-profile generation log (SHA-256 prefix 8b1fba1f257d).
The earlier upload had a documented readback. The later HX_4k720 log
identifies the selected profile but does not hash the file at capture time.
No independent evidence identifies this package as version 3.7. The
separate local K DLL exposes D3D12 without Vulkan, so it was excluded.
Neither game nor its profiles were modified for these desktop tests.

A controlled intervention used two old 256x144 HDR inputs (5632 and 6088)
in a synthetic scene at (544,384) on a 1280x720 background of 0.001,
alpha one, depth 0.25, zero motion, pre-exposure one and auto exposure.
Larger inputs repeated the canvas and cropped it to fit, changing image
statistics, especially at 1080p. At frame 3 lift only 35 / 30 isolated
dark input samples in x=[54,120), y=[48,71) below half the second-darkest
neighbor, averaging neighbors at or above that neighbor. Hold through
frame 9. Both branches matched for the first three frames. Reset only at
frame zero. Measure the peak linear Rec.709 luma deficit relative to the
lifted branch per site within a 3x3 input-pixel footprint. Areas count
deficits over 35% divided by the squared scale. Windows can overlap.

| Input to output | Zero jitter final median peak, % | Variable jitter final peak, % | Variable jitter final area | Variable jitter footprint CV, % |
|---|---|---|---|---|
| 1440 to 1440 | 36.3 / 51.2 | 44.5 / 58.0 | 1 / 2 | 1.29 / 1.46 |
| 720 to 1440 | 45.8 / 65.5 | 63.8 / 71.5 | 1.75 / 2.75 | 2.10 / 2.95 |
| 720 to 2160 | 77.5 / 83.3 | 69.5 / 77.2 | 1 / 2.83 | 1.37 / 1.55 |
| 1080 to 2160 | 44.6 / 66.1 | 61.8 / 71.1 | 1.75 / 2.25 | 1.98 / 2.65 |

Zero-jitter final median area was 1 / 2 at every ratio. At 3x the
first affected frame already reached 66.7 / 80.6%. Crop means differed
by at most 0.42%. The 2x results track each other more closely than
the two 2160 outputs. The 3x contrast increase exceeds simple geometric
enlargement in this test. Variable jitter used (5f mod 11 - 5)/11 and
(7f mod 13 - 6)/13 without resampling the input. Median temporal CV
of original footprint luma over frames 6 through 9 does not peak at 3x.
This stress test cannot determine jitter sign or reproduce game motion.

### Alpha and the post chain

In nine older HX probe interiors, alpha matched the input replicated
3x with at most a one-output-pixel shift per axis. In the two probe
regions (162,144,198,69) there were 30/181 and 31/136 dark output pixels
with uniform 3x3 alpha. In 5x5 windows, alpha range divided by maximum
exceeded 50% for 97.2 / 97.1% of dark pixels and 11.9 / 10.4% of others.
Shared texture structure can explain that association. Replacing only
input alpha with one on frames 3 through 9 at 3x and zero jitter changed
2,322,432 output alpha values per run and zero RGB bits in the 768x432
crop. This bounds direct HX dependence in that fixture.

Inspection of the local external Full and Lite 720 to 2160 final shaders
found a destination read preserving destination alpha. Whether it has
been freshly written when Game TAA is skipped is unresolved. A game
pass could consume alpha after reconstruction. The desktop test excludes
that pass. The 022055 HX/Full flips 38197/38750 and 022300 flips
42267/42781 had 1280x720 render and 3840x2160 post dimensions. They lack
same-frame pre-post pairs, viewport, scissor and sampler evidence.
A 4K presentation surface alone cannot identify effective resolution.

### Independent variable jitter validation

Run the local Vulkan reference in a fresh private directory under
artifacts with `--jitter-check --mvlo --4k720`. Other selectors are
`--4k1080`, `--4k1440`, `--native1440`, `--e33` and `--1440p`.
Use `python tools/helixsr/check_byof_jitter.py PACK_DIR TRACE_DIR [...]`.
The 16 synthetic frames have independent varying X and Y, depth 0.25,
constant motion (2,-1), and resets at 0, 12 and 15. The DLL receives
only current jitter and reset. Its recorded previous jitter therefore
independently checks the template roles. Compare the bound parameter
bytes, shader binaries, dispatch grids, and image and buffer descriptors
after normalizing the eight 512 KiB ring offsets and external handles.

All six profiles and a second 720 to 2160 run passed. Descriptor and
dispatch patterns repeat every two frames after initialization.
Seven differing words on slot reuse at frame 8 are outside bound ranges.
Swapping previous and secondary current pairs failed on all 15 history
frames per profile. The previous implementation replaced previous jitter
with current on reset, disagreeing in two bound words on each continuous
cut. Preserve the previous sample on continuous cuts while asserting
reset. Keep the prior fallback for discontinuities, build changes and
mode changes. This correction applies to the staged diagnostic BYOF
build and local history tools. The sibling checkout remains independent.
The desktop history unit test passed. A difference in reset parameters
does not explain persistent points in a window without resets.

### Resampled scene and independent desktop replay

An isolated local harness under artifacts/ps5ctl/resampled generated
a Vulkan replay plan directly from each private bundle. It used the
ViceFX hx_byof_patch_ubo body with a host cache-flush stub, reconstructed
storage images and samplers, a single recycled UBO and a queue wait
per frame. DLL and replay received identical CPU-generated RGBA16F
inputs, auto exposure, reversed depth 0.25 and zero motion. On the
RX 7800 XT, all 16 complete 720 to 2160 frames matched the DLL bit for
bit, including cuts 12 and 15, even with the old reset parameter rule.
The corrected rule closes the parameter mismatch. No RGB benefit was
observed here. This does not exercise ps5vk, the console ring, game
buffers, motion or post-processing.

For 32 more frames at each ratio use a static continuous scene sampled
at pixel center plus Halton(2,3) minus 0.5 in render pixels. A 256x128
patch at (512,320) includes Gaussian depressions (sigma 0.50 render
pixels), slanted lines (sigma 0.48), edges and two superposed sinusoids
on a 0.001 background. Reset only at frame zero. All 96 same-sign
DLL and replay outputs matched bitwise. Compare the four input jitter
sign combinations in the replay against the unjittered continuous scene
at output centers. Final 16 frames, red channel in achromatic inputs,
mean absolute error as percent of background. Parentheses give mean
per-pixel temporal standard deviation in the same units.

| Scale and supplied signs | Dots | Thin lines | Edges | Texture |
|---|---|---|---|---|
| 1440 native, -/- | 0.198 (0.015) | 0.527 (0.082) | 0.640 (0.065) | 2.563 (0.253) |
| 720 to 1440, -/- | 0.343 (0.023) | 0.449 (0.089) | 0.489 (0.076) | 2.604 (0.515) |
| 720 to 2160, -/- | 0.442 (0.097) | 0.532 (0.179) | 0.535 (0.135) | 1.867 (0.542) |
| 720 to 2160, +/+ | 0.645 (0.677) | 3.219 (3.529) | 2.513 (3.306) | 7.297 (2.422) |

Both negative signs minimized dot, line and edge MAE at all ratios.
Native texture MAE favored +/-. In 36 interior 16x16 cells, median
peak deficit at -/- was 58.1%, 72.0%, 74.3% at 1x, 2x, 3x. The median
area below 65% of background divided by scale squared was 1, 1.50,
1.56. Mean temporal SD of peak deficits was 0.66, 2.11 and 1.91
percentage points, rising to 9.53 at 3x with +/+. This tests the
DLL convention given a known sampling offset. The game might report
a different offset or phase.

### Check the sampling phase before changing jitter

The upscaler counter and jitter at +0x1c8 and +0xf8/+0xfc change
during apply. In the baseline 72-phase startup log all 12 calls advanced
one step, with each following before-value equal to the preceding
after-value. These startup calls had no inserted HX block. In the later
256 HX records the UBO used the negated game values throughout. Raw X
ranged from -0.4902 to +0.4988, Y from -0.4969 to +0.4920. F4 reads
after apply. No projection matrix or simultaneous measured shift was
found. The older .hxp headers lack usable jitter and the CPU trace
alone cannot identify which phase sampled the scene. Leave BOTH FLIPPED
unchanged. The 1440 motion calibration is separate from this question.

For a future authorized test use a locked, static, textured scene with
no player motion, moving shadows or wind in either crop. Collect one
continuous 256-record HX trace and at least 12 valid distinct-phase
pairs at 720 to 2160 with unchanged build and TAA. Run
`python tools/helixsr/calibrate_jitter.py TRACE LOG PAIR1 PAIR2 ...`.
It matches each header's UBO to the 72-phase cycle and fits subpixel
sampling displacement by low-frequency Fourier phase independently
in both input crops. It reports signed render pixels per game unit
and lag -1/0/+1 relative to post-apply. A lag of -1 would implicate
pre-apply. Reject drift, ambiguous fits, insufficient spread or crop
disagreement. Repeat across scenes to exclude camera or object motion
correlated with jitter. The standalone test passed 15 known shift,
scale and sign cases plus four rejection cases, also when substituting
the recorded phase table. No real-game phase fit has yet been made.

### Selectivity of spatial corrections

Offline 3x replay with correctly signed Halton offsets added artificial
4%-of-background samples in a flat strip, either every fourth frame or
continuously. Compare peak deficits over the last 16 frames and the
0.5th-percentile dark contrast of the legitimate dot and wire regions.
The shader rules were emulated on the CPU for this achromatic scene.

| Input treatment | Intermittent / persistent median deficit | Dot / wire contrast |
|---|---|---|
| Unchanged | 38.3 / 82.5% | 39.4 / 67.8% |
| Normal replacement | 0.2 / 0.2% | 23.9 / 67.8% |
| Strong replacement | 0.2 / 0.2% | 21.7 / 52.9% |
| Selective floor | 23.3 / 39.5% | 38.3 / 67.7% |

Strong edited 2,927 wire samples. Normal and the floor edited none
there. The floor touched 280 legitimate dot samples versus 588 for
normal. The offline floor tests luma below 0.33 times the second
darkest neighbor and seventh darkest below twice the second darkest,
then raises luma to 0.55 times the second darkest preserving chroma.
It increases intermittent peak SD from 0.8 to 3.9 percentage points.
A stricter isolated test below 25% of minimum with neighbor range
under 1.25x caught just 1/35 and 0/30 selected real samples.

In the zero-jitter 5632 and 6088 desktop fixture the floor edited
22/35 and 26/30 sites. Median deficits versus full replacement fell
from 77.5 to 69.5% and 83.3 to 65.7%, crop means up 0.008 and 0.053%.
The fully lifted branch is a comparison reference, not ground truth.
At all 65 sites input alpha was also below half its second darkest
neighbor. Alpha and luma are strongly correlated in these two inputs
(log correlation 0.982 and 0.975). Alpha alone cannot classify defects.
No filter enabled by default. The synthetic detail loss and temporal
tradeoff argue against shipping an unconditional spatial replacement.

A further 32-frame 720 to 2160 control used the first 32 offsets
from the recorded game cycle to resample the same analytic scene.
The independently packed Vulkan replay and DLL with both signs negated
again matched in every RGBA16F word. Giving the replay previous/current/
next offsets against the same samples produced line temporal deviations
of 2.756 / 0.177 / 2.739% and dot deviations of 0.554 / 0.094 / 0.547%.
This demonstrates sensitivity to phase without identifying game phase.

### UBO and subgroup controls

All six bundles request wave64 and low-resolution motion. Static analysis
found 48 dynamically indexed binding-zero loads per profile and 230 or
372 constant loads beyond byte 15, with maximum offsets 644 or 660.
The 720 to 2160 plan uses subgroup-broadcast indices followed by scalar
component extraction across four pipelines. The old binding-nine probe
instead loaded divergent whole vectors. Both have 16-byte array stride.
ps5vk_draw.c sets structured UBO stride 16 and record count size/16.
The SSBO path counts raw bytes. ps5vk_compute.c permits 32 or 64 in
compiler metadata. The previous read-only check for existing machine
ISA returned FTP 550, leaving actual console instructions and wave
width unknown. The probe failure alone does not establish a Model E
read failure.

Compile ubo_sentinel.comp with glslang for Vulkan 1.1 and validate with
spirv-val. Disassembly confirmed stride 16 and fixed, broadcast, scalar
divergent and vector reads. Build ubo_sentinel.cpp against desktop Vulkan
1.3, then run `sentinel shader.spv 32` and `64`, each also with
`fault` appended. All 2048 lanes passed on RX 7800 XT and BC-250
RADV GFX1013. Flipping word 161 detected 2048 fixed, 32 or 64
broadcast, one divergent and four vector mismatches as expected.
Only the standalone synthetic test binaries and independent shader
went to the BC-250. Neither driver is ps5vk.

BC-250 with cyan-skillfish-governor-smu active, auto performance level,
1000 to 1850 MHz configured and 85/75 C thermal thresholds. Repeating
512 ordered dispatches per submission for three seconds per wave drove
hwmon from idle 1000 through 1200, 1400 and 1700 to 1850 MHz at roughly
one second, then sustained 1850. Samples were 46 to 51 C and 49.6 to
68.2 W. The idle pp_dpm_sclk active line disagreed with hwmon. GPU
busy percent was unsupported. No clocks or governor settings changed.

Separately the 023019-shot local log contained 126 successful HX pipeline
compilations, 62 to 1069 ms each and 21055 ms summed. No explicit
shader-cache hits or failures were found in the available logs. Timings
cannot establish hits in the default /app0/ps5vk-shader-cache.

### Opt-in pairing and calibration build

In WSL run `HX_PAIR=1 bash tools/helixsr/build_hdr_sanitize.sh`.
This uses a temporary sibling source snapshot and replaces the older
HDR probe in this diagnostic variant. Local output
`artifacts/hdr-calibration-v2/vicefx-hdr-sanitize.elf` was 21,208,072
bytes with SHA-256 prefix 466c4385634f, module 592aee11. The original
bdeaf20f build remains separate. No installation or console validation.
This build predates the separate loading and shader cache changes.

Both diagnostic requests are off by default. Each requires SDR, no FG,
Sharpness or Color, 1280x720 render and 3840x2160 output. The normal
pair permits Full or HX. The calibration request requires HX. The
worker uses one reusable 7,602,432-byte buffer, one descriptor set
and a bounded CPU command copy. GPU pre/post passes cover two 256x128
input regions at (512,384) and (896,512) and their corresponding
768x384 RGBA16F results. A full pair also saves the corresponding two
6x3 arrays of SDR tiles. The header records block, call, family, build,
sizes, reset, requested TAA skip, resource low-word tags, jitter values,
counter and period. Tags are not complete texture descriptors.

The superseded first version required original bytes in the same linear command buffer
before the flip label, unchanged call number, expected next flip,
exact GPU block marker and label, and both pre/post region markers.
Reject split, direct or ambiguous paths, stale markers and incomplete
files. The game may separate the block and flip, in which case there
may be no accepted pairs. No claim of synchronization is warranted
before a successful real capture. The mapping assumes nominal 3x
coordinates. Neither active viewport/scissor nor a later resample or
sharpening pass is observed directly.

* For one full pair use `ps5ctl.py pulse pair.request` and disarm with
  `ps5ctl.py off pair.request`. Require the unique HX pair matched and
  subsequent HX pair saved lines for its flip. Pass the local .hxpair
  and log to read_pair.py. A rejected attempt requires a chain switch
  before retry. Never mix a second request into an active one.
* For calibration first collect one uninterrupted jitter.request trace.
  Hold BOTH FLIPPED, TAA, build, camera, exposure and scene fixed.
  Use `ps5ctl.py pulse calibrate.request` and leave it present until
  `HX calibration complete` with 12 phases. Disarm with
  `ps5ctl.py off calibrate.request` on completion or interruption.
  The burst keeps the same correlation checks and stores only header
  and both input crops per accepted .hxcal (524,544 bytes each).
  The worker reuses its buffer after closing each file, skips duplicate
  phases with a varying delay, and limits collection to 36 attempts
  and a 90-second polling deadline. A stalled or cancelled burst may
  leave a partial batch. Never infer flicker frequency from sparse pairs.
  Give calibrate_jitter.py the single trace, matching log and 12 files.
  Require one complete batch, matching phase progression and continuous
  block/call deltas. The emitted jitter is the CPU value passed to the
  patcher. Shader interpretation still requires separate validation.
* Offline checks passed pair_link_test.cpp, test_read_pair.py,
  test_pair_worker.py and test_calibrate_jitter.py with local NumPy and
  g++. The worker mock uses a deliberate 12-frame cadence, forcing
  duplicate deferral, holds the switch and checks timeout. Reader tests
  include an end-to-end synthetic batch and 18 invalid batch cases.
  The desktop Vulkan test checked all 655,360 texels and markers for
  the final pre/post shaders at wave32 and wave64, zero mismatches.

For a future authorized console session first record running title,
settings, switches, launch profile, existing logs and recovery ELF.
If a new payload is required use only ps5ctl.py cycle with the verified
ELF and require confirmed closure before launch. Never launch over a
running game. Obtain owner's positioning confirmation before each
capture. Require positive completion logs before releasing the owner.
Compare HX and Full at identical 720 to 2160 geometry with controls
off. Use individual F4v shot-real for GAME TAA at those dimensions.
For native reference select ROCKSTAR NATIVE in the menu under launch
QUALITY, require restored game slot 10, 2560x1440 render/post/return,
both scales 2/3, stopped neural block counter and no deferred reset.
Use shot-real only there, never F4k. ViceFX remains loaded. Restore
initial configuration, caps off, and all request switches disarmed.
Do not compare across camera, lighting, resolution or post changes
as though they were an isolated model change.

### Model loading: shader cache, memory and progress (2026-12-19)

Applied to the ps5-vicefx working tree, not committed, **not yet run on the PS5**.

Measured on the PS5 before this change (existing logs):

- Shader compilation per HelixSR load: medians 2.4 to 4.2 s by size pair, 5.3 s at most. FSR4 Lite about 3.0 to 3.4 s,
  Full 10.1 to 11.3 s (12.5 s at most). A repeated load in the same session cost the same.
- Free kernel memory fell by one 64 MiB heap chunk across loads in one log, and by 16 MiB in later builds.

Causes and changes:

- The driver's cache pointed at `/app0`, and no log shows it working. `build-lsfg.sh` now redirects it, in the copy of
  the archives, to `/data/ps5-framegen-cache/<hash>` (`fsr4/shader_cache.h`), for FSR4 / HelixSR pipelines only.
- The whole model file (5 to 11 MB) stayed in memory through all compiles. It is now read in parts (`f4_stream.h`): the
  checksum first, then each shader and buffer. A file changed in between is refused.
- `heap.cpp` (`G6_HEAP_KEEP_STACK`, model builds) no longer gives the compiler's only free 32 MiB stack block to smaller
  requests, unless the kernel has no memory left.
- The worker runs build steps for up to 4 ms a tick instead of one step a tick. A compile is never split.
- The menu shows progress and the failure reason (`f4_load.h`).

Checked on the PC only:

| Check | Before | After |
|---|---|---|
| Kernel memory taken by repeated HX / Lite / Full loads, heap model | 128 MiB | 16 MiB |
| Largest part of a local HelixSR bundle held in memory | 5.0 to 5.9 MB (whole file) | 297 to 384 KiB |
| Worker ticks for a HelixSR load, simulated | 26 | 17 compiling, 5 with cached shaders |
| Module span, BYOF build, of the 32 MiB region | 688 KiB to spare | 464 KiB to spare |
| Module span, external build with diagnostics | not measured | 176 to 240 KiB to spare |

The cache test links the driver's real PS5 object on Linux (cold, warm, damaged, cut, unwritable, crash marker, size
limit). The six local bundles read in parts match the whole files byte for byte. The BYOF, stability, external and both
diagnostics builds link offline, with no new imports in the BYOF module.

Still open, console only: whether `/data` is writable for the cache from the game, the time of a warm load, the cost of
writing the cache in a cold one, the free memory after repeated switches, and the picture from cached shaders. The log
has a `shader cache:` line once a session and a `LOAD` line per load.

Build overlays must copy `build-lsfg.sh`, `shader_cache.h`, `f4_stream.h` and `f4_load.h` too (done in
`build_hdr_sanitize.sh`, `build_hdr_probe.sh` and `build_external_f8.sh`).

### Independent load review and regression tests

The worker polls the requested mode about twice per second. Within a
build tick it checks elapsed time **after** each indivisible step.
The 4 ms budget cannot interrupt a checksum, compile, cache I/O or
allocation. Cancellation therefore applies at the next worker decision
after the new switch is visible. A negative control against the previous
selection code continued building after GAME TAA and republished a stale
READY family after a mode change with no recent key. The reviewed worker
cancels an unsubmitted load on disable, family or size change, suppresses
publication of the wrong family during a pause, and preserves instant
TAA return to a completed compatible chain. The original drain still
waits for render-thread exit and the GPU marker. Its existing fallback
after three seconds and 30 more calls assumes an unreported block was
never submitted. That assumption needs hardware observation.

The versioned failure text now uses atomic byte accesses and checks the
version, state and variant after copying. The stream compares nanoseconds
as well as seconds and size, so a same-second write with a distinct mtime
is detected. Replacing a pathname leaves an already open descriptor on
its original file. The checksum precedes streaming. A writer preserving
size and mtime, or a filesystem with coarse timestamps, can defeat the
final metadata check. Keep model files immutable throughout a session.

The cache key covers the compiler build, SPIR-V, entry point, binding
layout and compilation options. The directory tag also incorporates the
linked driver archives. Startup eviction now skips non-hex names and
reported symlink directories. Use a dedicated cache root. The 64 MiB
limit is a startup sweep threshold, with a target of 48 MiB on overflow.
It does not bound growth within a session. Out-of-scope driver calls
bypass F4 accounting and its pre-store unlink. The scope flag is global,
so accounting assumes the serialized pipeline creation path. The
loading marker covers build and early insertions (120 counted inserts),
without distinguishing a crash from a normal close in this interval.

On Linux, run the ViceFX fsr4/tests scripts run_model_switch_test.sh,
run_build_tick_test.sh, run_chain_load_test.sh with the six absolute
bundle paths, and run_shader_cache_test.sh. The switch test extracts
the selection and transition cases from f4_tick with mocked GPU, render
and allocation callbacks. Cancellation, stale keys, failed-variant
retry and drain passed. The budget test injected failure at each step.
The chain test passed 344 checks including EOF after a partial read,
same-second replacement, concurrent menu reads and six full comparisons.
ASan and UBSan were enabled except alignment for the existing packed
tables. The real driver cache object passed 68 checks. Heap, bundle,
PM4, F4o/t/v, F5 and render statistics host tests passed.

The shadow test passed in report mode with the shipped headers, WSL
lavapipe and the local PS5SX2/3rdparty/vulkan/include headers via
CPLUS_INCLUDE_PATH. LIBRARY_PATH pointed at a temporary directory with
libvulkan.so linked to the installed libvulkan.so.1. No package install.
This exercises MOTION and FSR3 synthetic shadows, without testing the
HX reconstruction or proving improvement over a prior shader revision.

#### Memory accounting and future hardware measurement

* Transient host data per HX load fell from a whole 5012 to 5932 KiB
  bundle to a largest shader allocation of 297 to 384 KiB. The 720 to
  2160 pair went from 5012 to 378 KiB. Weights stream into their final
  buffers. Compiler workspace, stack and cache I/O remain additional
  costs. These component sizes are insufficient to infer peak RAM.
* Persistent module storage includes a 64 KiB read buffer and 143,952
  bytes of table space. In the host allocator model starting at 64 MiB,
  after 20 HX/Lite/Full rounds the kernel chunks retained were 192 MiB
  before, 128 MiB streaming only and 80 MiB streaming with stack reuse.
  The saved 112 MiB is modeled retention. The compiler's 32 MiB block is
  reused within the heap and should not be added again.
* Active GPU resources are separate. The unchanged 720 to 2160 plan
  estimates 319.16 MiB including 113.26 MiB buffers, 189.84 MiB images,
  64 KiB UBO ring and 16 MiB allowance. Actual tiling, pool reservations
  and dedicated allocations require runtime measurement. The diagnostic
  pair buffer adds 7,602,432 bytes on first use until chain release.
  Twelve calibration files total 6,294,528 bytes on disk and share the
  same buffer. The superseded same-buffer ticket occupied 65,656 static bytes.

For a later authorized console session record build and directory tag,
firmware, profile, game state and every relevant switch. Keep model,
input/output, FG, Game TAA, sharpness and color fixed. Use the cache-off
switch before session start as a compile-only control. For a cold run
use an empty dedicated cache with prior data preserved. Record the
startup cache line, time from menu selection to first inserted and
completed block, LOAD total, ticks, longest step, read/compile/write
times, hits, failures and actual directory growth. Wait past 120 inserts
and verify the marker cleared. Force a real unload via a different model
and return, then repeat after a clean restart with the same tag. TAA
alone can retain READY and cannot demonstrate a warm disk hit.

At module start, after reservation, READY, release and each repeated
round log heap chunks and peak, pool occupancy, dedicated allocations
and kernel largest 2 MiB-aligned free block. The largest contiguous
block is not total free memory. Compare at least 20 matched rounds
including one cancellation and one retry. For image validation require
accepted same-phase pairs from both cold and warm loads with stable
camera, exposure and input. Compare linear RGB and alpha before post,
then matched SDR crops and temporal residuals. Reject changes of scene,
phase, lighting or history. Use the prior capture safety procedure.

Final isolated WSL builds under `artifacts/hx-review/verified` used
separate temporary mounts and preserved the previous outputs. All
three external build overlays include build-lsfg.sh, shader_cache.h,
f4_stream.h and f4_load.h. Both linked the same driver archive tag
and added no undefined symbols versus the pre-integration BYOF module.

| Build | Payload SHA-256 prefix | Module span | Free in 32 MiB |
|---|---|---|---|
| Previous BYOF | existing baseline | 0x1f54000 | 688 KiB |
| out-byof/vicefx-helixsr-byof.elf | e1affa571d4a | 0x1f8c000 | 464 KiB |
| out-stage1/vicefx-hdr-sanitize.elf | 3b16d4a14f65 | 0x1fd4000 | 176 KiB |

The diagnostic supersedes the earlier standalone calibration build for
the integrated test. The 12-phase worker mock, paired reader, calibration
fit and batch rejection tests passed. The final diagnostic SPIR-V
matched all 655,360 synthetic texels and markers at both subgroup sizes
on desktop Vulkan. No payload was installed and no console was accessed.

### Loader stress follow-up (offline, 2026-12-19)

The private WSL runs in `artifacts/hx-stress-review` preserve the previous
builds and stress suite. The eight source hashes matched each checkout
before the harness rewrote paths. Normalized SHA-256 prefixes for
`fsr4_f4.inc` and `f4_stream.h` changed from 97c6d76126e22da7 and
dd62cf5e83947e6d to 4682f90f3fa11391 and 536eb45b4c794fab. The other
six sources stayed identical. All eight original model file hashes
were checked again. The harness uses the real loader, heap and cache
object with simulated GPU execution, allocations, compiler and clocks.

* Returning to GAME TAA after about 50 inserts and closing after 60 s
  idle used to wipe 23 cached shaders at next start. All 23 survive.
  A warm disabled chain clears its early marker only after render
  quiescence and GPU completion. Resuming it before 120 inserts re-arms
  protection before publication. A stalled GPU keeps the marker.
* Restoring a missing HX file after another size became READY used to
  leave the original size idle without feedback. It now returns to
  READY. Each failed variant gets one automatic retry per selection
  after another size runs in the same family. Repeated failures stay
  blocked until explicit reselection. The menu keeps a per-size reason
  even if a different load overwrites progress. Mutable HX error text
  has a generic file-error fallback after that switch.
* In-place overwrite at each load tick formerly sent 165 HX, 68 Lite
  and 91 Full altered shaders to the mock compiler. All three counts
  are now zero. All 21/11/15 corrupt loads were rejected. A rename
  can safely finish on the still-open original. Initial checksum
  processing saves an eight-byte FNV checkpoint per 64 KiB plus the
  initial value. Shader fetches rehash complete intersecting chunks
  and copy the verified bytes before compilation. This costs under
  two extra chunks per shader without a separate full-file pass.
  This detects accidental corruption, with no authenticity guarantee.
  Weights and templates retain the original metadata check.
* Truncation used to report six spurious compiler failures in each
  external FSR4 family. Both now report zero. Tests cover null code
  versus actual pipeline rejection, a changed shader body with the
  original timestamp restored, reason retention, retry bounds, pending
  GPU and render work, reactivation and marker expiry.

| Ten rounds of eight models | Original whole-file base | Before fixes | After fixes |
|---|---:|---:|---:|
| Compiles / hits | 1313 / 0 | 49 / 1264 | 49 / 1264 |
| Heap reservation (MiB) | 192 | 80 | 80 |
| Host peak excluding stacks (KiB) | 14926 | 1889 | 1890 |
| Host live at end (KiB) | 40 | 0 | 0 |
| Simulated GPU peak (MiB) | 303 | 303 | 303 |

Three alternating 80-load runs on tmpfs took 6.20/5.80/5.38 s before
and 6.32/5.88/5.71 s after. Median user CPU time rose from 2.36 to
2.40 s. These include harness work and concurrent host load. Measure
real cold and warm wall time separately on console as described above.
The disk sweep hit a 280 s timeout on some jobs. All 16 jobs per
revision passed on tmpfs using the same executables and verified files.
The three final failure sweeps injected 605 Vulkan errors in total.

| Isolated build under hx-stress-review/build | Payload SHA-256 prefix | Module span | Spare |
|---|---|---|---|
| out-byof/vicefx-helixsr-byof.elf | 855b8078cc3a | 0x1f8c000 | 464 KiB |
| out-stage1/vicefx-hdr-sanitize.elf | 13e325abb9ce | 0x1fd4000 | 176 KiB |

Both retained their prior margins and added no undefined module symbols.
The build tick, model switch, HX bundle, chain load (346), shader cache
(68), heap, PM4 (234), pair link, 12-phase worker, paired reader and
calibration tests passed. Desktop Vulkan wave32 and wave64 matched
655,360 synthetic texels and markers each. No PS5 access or installation.

The Vulkan shadow frame-generation test also passed. The final steady
run passed 1,658,394 checks. Two rounds under ASan and UBSan passed
339,578 checks (alignment sanitizer disabled by the harness). The
threaded TSan run passed 168,855 checks. Random sessions 0-119 plus
200-229 under ASan/UBSan for the latter 30 had zero bad sessions,
including 50 intentional interrupted exits across both groups. These
checks cover host logic and simulated recovery. GPU execution, real
cache performance and reconstructed image quality remain unmeasured.

### Base PS5 live loader check, 2026-12-19

Diagnostic 13e325abb9ce, one confirmed-closed cycle, QUALITY launch
2560x1440 render and post. The 720-to-2160 reset returned 3840x2160
with scales 1/3 and 1. FG off, SDR, Game TAA skip, exposure cap off.
The cache started empty. During the live reset an intermediate HX
720-to-1440 load was cancelled, so the first HX 4K result already
had 10 hits. It is only partially cold.

| Variant | First ready load | Cached reloads | Chain MiB |
|---|---:|---:|---:|
| HX 720 to 4K | 2213 ms, 6 compiled | 1146 / 1157 ms, 16 hits | 310.2 |
| Full 720 to 4K | 9347 ms, 14 compiled | 1832 / 1775 ms, 14 hits | 237.5 |

These are LOAD times within the same process. Full's longest cold
step was 3023 ms. No bad cache entries or failed stores were reported.
37 files occupied 799652 bytes. The 344 MiB reservation reduced the
largest aligned free block from 558 to 214 MiB. It settled at 208 MiB
across the subsequent switches. Module Vulkan use was 348.3 MiB for HX,
275.6 for Full and 38.1 after releases. The module heap held three
chunks. These readings exclude other pools and the compiler arena.

The 256-frame HX jitter trace had 72 distinct pairs, no resets, gaps
or previous-value mismatches. The first calibration allocated 7.3 MiB
then rejected the pair before a match. Its generic message cannot
distinguish linkage, completion, capture and file failures. No valid
12-phase calibration was produced by that attempt.

### GPU interval diagnostic (135680ae842f, 2026-12-19)

The first diagnostic also rejected one individual Full and one HX
request. It required one linear command buffer. The earlier DCB probe
records a separate short presentation buffer on a different thread.
The generic old rejection alone does not identify the failed check.

The replacement checks both block timestamps strictly inside consecutive
presentation timestamps, with the same GPU packet type. It flushes CPU
cache lines and checks host generation ownership of the eight block
slots and 64 presentation slots. The completion marker is a readiness
bound. The shader-written markers, neighbor checks, current label
before and after copying, and log/header agreement remain mandatory.
The two command-buffer headers and thread identities are diagnostic.
A previous flip can arrive late and another apply can already be
counted. Neither event alone chooses a frame. Timing orders observed
GPU work, without independently identifying the physical queue.
Compact calibration retries only after observed completion, within
the attempt and deadline bounds. No ordinary frame is saved on
rejection. Host tests exercise different buffers, the delayed earlier
flip, a later marker, strict boundaries and stale generations. The
diagnostic build has 240 KiB of module space left.

### Accepted base PS5 pairs and calibration limits

The loader confirmed closure and one launch (PID 125), the in-process
image checksum and successful module start. All 14 saved captures used
distinct render/present command buffers and threads. Every block began
and finished strictly between consecutive presentation timestamps.
This confirms the old same-buffer requirement was incompatible with
these frames. Both 7,602,432-byte pairs and twelve 524,544-byte phase
files passed local header, timestamp, size and log validation. HX
block 13074 matched flip 13660, Full 14667 matched 15400. Both used
720 to 2160, reset zero, SKIP requested, FG off, exposure ceiling off.

Each input site below is over 50% darker than the second darkest
of eight immediate neighbors. Require that reference to exceed 35%
of the crop median, omitting four input pixels at the edges. Measure
the same deficit at radius three on output. Within ±2 output pixels
of the nominal 3x center, take the highest HDR deficit and sample
the SDR deficit at that location. Use Rec.709 RGB weights. SDR values
are display codes, with no assumption of linear light after post.

| Crop / model | Input sites | Median input | HDR peak | SDR at peak | HDR at nominal center |
|---|---:|---:|---:|---:|---:|
| Brighter HX | 129 | 78.5% | 60.9% | 32.4% | 39.7% |
| Brighter Full | 111 | 78.6% | 24.4% | 10.4% | −9.3% |
| Darker HX | 450 | 82.6% | 47.5% | 27.9% | 20.0% |
| Darker Full | 475 | 83.3% | 28.5% | 15.6% | −28.6% |

The higher HX contrast already appears before game post-processing.
The direction persists at 35% and 70% input thresholds and with no
peak search. A negative center deficit means the sample is brighter
than its local reference. The controls do not share an identical
input. Best integer input offsets (Full relative to HX) were (0,1)
and (4,3), with correlations 0.967 and 0.934 in the interiors. No
sites met the threshold in both frames at the same aligned pixel
inside 16x16 tiles requiring correlation above .90 and means within
5%. Interpret the table as independent distributions. It cannot
demonstrate causation, temporal flicker or an exact point count.
RGB was finite throughout. Full output alpha had 36 and 1789 NaNs
per 294,912 pixels, HX had none. Only 0 and 4 of the selected Full
HDR peaks coincided with invalid alpha. The destination alpha under
SKIP has no demonstrated validity or causal connection to RGB.

The 12-phase batch (flips 17307–17400) passed phase progression,
uniqueness, reset and continuity checks. The calibration fit correctly
rejected it. Bright/dark crop mean ranges were 0.07327–0.10338 and
0.01899–0.02742, changes of 41% and 44%. Their correlation was .9966,
with 1.34% coefficient of variation in the ratio. This suggests
shared brightness variation across the two observed regions. The
median absolute residual gain of 32x32 tiles after dividing by each
crop's gain was 1.43% / 0.99%, p95 16.4% / 7.3%. Local motion or
lighting is still plausible. Neither whole-frame gain nor exposure
alone is identified. Normalization alone still failed phase checks.
No jitter sign change was made.

Post-apply offsets had standard deviations (.350,.286) render pixels.
The −1 and +1 hypotheses gave (.252,.276) and (.100,.281). The last
X spread fails the .15 minimum. Eight blocks per shot repeats after
nine phases. The offline adjustment requests at least eleven blocks
after an accepted sample, skipping twelve if late. Across all 72
starting phases of the observed cycle, a fixed step of 11 gave 12
unique offsets, minimum axis spread .259. Step 13 gave .250. The
original fitted cadence (eight, then a duplicate deferral) failed
the spread check for 23 of 72 starts. With synthetic stationary
textures and known negative XY displacement, 11 and 13 recovered
lag zero for all 144 trials. This does not establish the game's sign.
The adjustment changes neither the drift test nor fit thresholds.

Memory observations on PID 125, MiB unless stated otherwise:

| Event | Largest aligned / observed free direct | Module Vulkan in use | Heap tails / reusable KiB |
|---|---:|---:|---:|
| Before reservation | 558 / 558 | 38.1 | 40959 / 32768 |
| After reservation | 214 / 214 | 38.1 | 40959 / 32768 |
| HX 4K load first step | 210 / 210.2 | 38.1 | 40181 / 33524 |
| HX 4K ready | 210 / 210.2 | 348.3 | 40181 / 33524 |
| HX pair buffer | 208 / 209.2 | 355.5 | 40181 / 33524 |
| Full ready | 208 / 209.2 | 275.6 | 38933 / 34760 |
| Full pair buffer | 208 / 209.2 | 282.9 | 38933 / 34760 |
| HX calibration | 208 / 209.2 | 355.5 | 38933 / 34760 |
| Final release | 208 / 209.2 | 38.1 | 38933 / 34760 |

Reported direct memory totals 12,438 MiB. The ascending range walk
is a lower bound. The small gap to the 2 MiB-aligned largest extent
does not show severe fragmentation in the visible ranges. VMA
reserved 440 MiB, including 344 for reconstruction. The module's
three heap chunks total 208 MiB, largest reusable record 32 MiB.
Tails and reusable records are constrained by alignment and compiler
stack retention. Their sum is not a single allocatable block. The
API does not expose total free system RAM, process RSS headroom or
instantaneous peaks in these readings. Heap/VMA and directly mapped
regions can overlap in accounting. Do not add them. HX and Full
4K loaded with 16/16 and 14/14 hits after restart. The final status
matched the initial switches with stats on, FG and upscaler off,
slot 10 restored and render/post/return all 2560x1440. No capture
request or exposure switch remained active.

### Temporal controls and optional input lift, 2026-12-19

Readback of the console 720→2160 HX package matched all 5,132,536
bytes of the local bundle (SHA-256 prefix 8b1fba1f257d2350).
This checks the stored file, not every resident dispatch. The PC
reference was HelixSR 3.4.1, Model E, NVIDIA source 310.7.0.
The DLL and BYOF produced identical RGBA16F words on two additional
32-frame desktop sequences, untreated and CPU-preprocessed.

The matched Vulkan test used four frozen input crops and a resampled
analytic patch, 720→2160, identical jitter arguments, constant depth
0.25 and zero vectors. F8 used fixed exposure 64, HX auto exposure.
F8 pass zero reads history, recurrence, motion and depth and writes a
reprojected image. The final pass reads it and writes history, recurrence
and output. Clearing state and asserting reset each frame isolates their
combined effect. Use the matched-sign runs, not the preliminary F8 run.

| Mode | Four crop median peak range, frame 0 | Frames 16–31 | Intermittent deficit by phase, % |
|---|---:|---:|---|
| Full | 41–50% | 76–79% | 30, 30, 29, 27 |
| Full reset every frame | 41–50% | 37–52% | 42, 0, 0, 0 |
| Lite | 78–82% | 72–76% | 52, 48, 43, 38 |
| Lite reset every frame | 78–82% | 79–82% | 96, 0, 0, 0 |
| HX | 59–67% | 76–79% | 37, 22, 18, 17 |

An impulse every fourth frame on a flat field leaves residual contrast
between impulses. Full damps variation but retains persistent dots.
Frozen crops are not resampled game frames. This does not establish
which internal operation explains the PS5 contrast gap.

The diagnostic-only soft-lift.on switch uses the existing sanitize pass
and image. Strong and normal replacement take precedence. Lift toward
72% of the second darkest neighbor by 82% of the gap, tapering to zero
as second brightest / second darkest rises from two to three. On HX
the crop peaks fell to 36–38%, but median per-site temporal SD increased
on all four crops. Legitimate dot spatial SD fell from .0456 to .0358,
wire .1356 to .1331, texture .0926 to .0927. Desktop Vulkan wave32 and
64 preserved all six prior mode outputs byte for byte and alpha unchanged.
The tested soft RGB interiors agreed with CPU within one half-float step.
This adds no dispatch to the diagnostic. Leave it off.

A separate 32-frame synthetic control resampled moving dots and wires
(+.375,+.25 render pixels/frame) and a foreground occluder (+1.375,0)
with corresponding backward vectors, reversed depths .375/.75 over .25,
and zero-vector controls. Frames 16–31, normalized to the flat field.
Trail is mean absolute residual 1–4 render pixels behind the bar.
Impulse SD is over the per-frame median of six peak deficits.

| Variant | Dot / wire RMS error | Trail | Impulse SD | Persistent deficit |
|---|---:|---:|---:|---:|
| HX | .0086 / .0089 | .0174 | .2581 | .8421 |
| HX zero vectors | .0183 / .0142 | .0013 | .3380 | .8345 |
| Full | .0114 / .0109 | .0050 | .0287 | .8853 |
| Full zero vectors | .0250 / .0204 | .0023 | .0332 | .8882 |
| HX gated lift | .0081 / .0089 | .0186 | .0296 | .8658 |

The CPU prototype gates lift by previous sanitized luma at the same
texel, with zero support below .6 of the local reference and full
support above .8. Veto motion above .125 or a depth discontinuity in
the center/cross. This could reuse the diagnostic copy but would need
read/write ordering and reset handling. It worsened the trail and
persistent deficit, so it was not integrated. Zero vectors reduce this
one trail measurement while worsening moving detail. No game motion,
resource safety on ps5vk or console speedup is inferred.
