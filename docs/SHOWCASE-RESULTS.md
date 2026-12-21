# Showcase Results — Capture 01 (frozen scene, `720p → 1440p`)

Captured on 2026-12-21 on a base PS5 running `GTA VI` (`PPSA38500`). The four modes were captured in about 1 min 48 s, in the same session and the same frozen scene: daylight pier, fixed camera, time of day stopped. The game was not restarted between modes.

## Summary

- **HelixSR Model E (NT16)** costs 1.98–2.03 ms on the GPU and runs at 46.96 fps, close to the game's own TAA (47.27 fps). It is sharper than FSR4 Full in every region we measured, at about half of FSR4 Full's GPU cost.
- **HelixSR Model K** is the sharpest mode in all four regions. It costs 5.04–5.20 ms and runs at 43.66 fps (FG OFF). With `MOTION x2` frame generation it locks at **29.98 → 59.96 fps**.
- **FSR4 Full** improves clearly on TAA, but its micro-detail is softer than E and K.
- No mode had errors, build failures or skipped frames.

## Method

| Item | Value |
|---|---|
| Payload | `helixfx-external.elf`, build `s8.105`, 21,291,992 B, SHA-256 `2cdda72dcc8fab2af02ec1c88b942916df0bc9e92d9c7b84de01e1ce1626e19d` |
| Resolution | render `1280x720` → upscaler output `2560x1440` |
| Capture | real display scanout, `3840x2160` SDR 8-bit, converted losslessly to RGB PNG |
| Frame generation | OFF |
| RCAS sharpening | OFF |
| Color grade | OFF |
| Game TAA under the upscaler | skipped (`fsr4-skip-taa`, TAA `0.00 ms`) |
| Overlays | in-game menu hidden. The stats bar stays visible at the top of the full frames. |
| Measurement | settled 15 s status window per mode |

The character plays a small idle animation, so his pose differs between frames. All four zoom regions and the "static world" region (the right half, `1650x1940`) avoid the character.

### BYOF packs used

These are your own files, built locally with [ps5-helixfx-packer](https://github.com/mateusgiordani/ps5-helixfx-packer). The hashes identify the packs used in this test. Nothing here is distributed.

| Mode | File | Pipelines | Warm-cache load |
|---|---|---:|---:|
| HelixSR E (NT16, Wave32) | `model-e-w32-1280x720-2560x1440.hxbin` | 16 | 221 ms |
| FSR4 Full (`P5h_33`) | `fsr4-f8-full.f4bin` | 14 | 214 ms |
| HelixSR K (`HXPS5K01`, Wave32) | `model-k-w32-1280x720-2560x1440.hxbin` | 34 | 512 ms |

## Performance

| | Game TAA | HelixSR E | FSR4 Full | HelixSR K |
|---|---:|---:|---:|---:|
| Upscaler GPU, min / avg | — | **1.98 / 2.03 ms** | 4.00 / 4.12 ms | 5.04 / 5.20 ms |
| Whole-frame GPU, avg | 21.10 ms | 21.22 ms | 21.42 ms | 22.83 ms |
| FPS, 15 s avg (FG OFF) | 47.27 | 46.96 | 46.53 | 43.66 |
| Chain VRAM (320 MiB pool) | 0 | 142.5 MiB | 149.7 MiB | 263.7 MiB |
| Errors / build fails / skipped | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 | 0 / 0 / 0 |

**HelixSR K + `MOTION x2` FG ON (1440p):** **29.98 → 59.96 fps**, K GPU 4.72–4.80 ms, 178 MiB FG pool. This result comes from a separate FG-ON session, not from this FG-OFF battery.

## Sharpness

These are Laplacian variance values; higher means more high-frequency energy. The metric does not measure fidelity: aliasing and noise also raise it. The ROI rectangles are in 4K scanout coordinates.

| Region | Game TAA | HelixSR E | FSR4 Full | HelixSR K |
|---|---:|---:|---:|---:|
| Whole frame, HUD excluded | 39.23 | 93.91 | 72.70 | **120.70** (3.08× TAA) |
| Static world (right half) | 52.34 | 140.73 | 107.13 | **164.26** (3.14× TAA) |
| ROI 1, distant bridge, towers and cables (3×) | 39.31 | 102.19 | 100.50 | **186.31** (4.74× TAA) |
| ROI 2, tree canopy, boathouse siding and shade (2×) | 33.08 | 90.69 | 58.72 | **117.58** (3.55× TAA) |
| ROI 3, ice cooler, cans and deck (2×) | 220.12 | 404.13 | 338.87 | **419.24** (1.90× TAA) |
| ROI 4, propane tank lettering and shadow (3×) | 78.11 | 218.79 | 161.91 | **225.83** (2.89× TAA) |

## What the zoom panel shows

- **Bridge:**
  - TAA blurs the bridge and almost erases the power cables.
  - E and FSR4 Full give defined towers and pillars, but the cables come out broken into dots and dashes. These two are nearly tied.
  - K keeps the cables most continuous and the pillars and road sign firmest.
- **Boathouse:**
  - TAA washes out the horizontal siding.
  - FSR4 Full is darker and softer.
  - E and K separate the siding boards, thin branches, the AC unit and the window.
- **Cooler:**
  - E, FSR4 Full and K all rebuild the ice cubes, caps and can labels. FSR4 Full is a bit softer, and K is slightly crisper than E.
  - A circular in-game marker sits in the middle of the cooler in all four frames.
- **Propane tank:**
  - E and K draw the "amigas" lettering most clearly, FSR4 Full sits between them and TAA, and TAA is soft.
  - At 3×, all three neural upscalers show stair-stepping along the diagonal edge between the light wood and the shadow.

Images: the 2×2 overview (`panel_overview_2x2.png`), the ROI zoom panel (`panel_crops_2x_3x.png`) and the four full-resolution lossless PNGs go to the `helixsr-ps5-showcase` repository; they are not stored here.
