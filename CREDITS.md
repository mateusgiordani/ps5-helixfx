# Credits & Acknowledgments

**ps5-helixfx** is a community **GPL-3.0** fork built on top of multiple open-source PS5, Vulkan, and neural upscaling projects. Upstream credits below recognize original code, research, bug reports, and testing — they do **not** imply direct participation in or endorsement of this fork.

---

## Upstream & Core Projects

| Project / Author | Contribution |
|---|---|
| **[windystrife · ps5-vicefx](https://github.com/windystrife/ps5-vicefx)** | Direct upstream fork: ViceFX F4–F8 compute-chain runtime, FSR4 on PS5 (`FSR4-SOLIZ LITE` and `FSR 4.1.2`), FSR3 x2/x3/x4 integration, stats bar, and fan control. |
| **[Swordpdf · ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)** | Original project foundation: one-file PS5 payload (`native/one/`), resident auto-launcher (`native/auto/`), launch-time injector (`native/m2r/`), presentation pacing, `MOTION` frame generation, and in-game menu (`native/m3b3/`). |
| **[HSgod · Prism5](https://github.com/HSgod/Prism5)** | Open-source PS5 FSR 3.1.6 compute shaders integrated as the opt-in Prism5 FSR 3.1.6 upscaler path (`native/m3b3/fsr4/prism5/`). |
| **[lonewolf0622 · HelixSR](https://github.com/lonewolf0622/HelixSR)** | Local Model E and Model K Vulkan compute shader preparation and execution framework ([SOURCE.md](https://github.com/lonewolf0622/HelixSR/blob/main/SOURCE.md), [THIRD_PARTY_NOTICES.md](https://github.com/lonewolf0622/HelixSR/blob/main/THIRD_PARTY_NOTICES.md)). |
| **[Mihawk-99 · PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)** | GPL-3.0 PS5 Vulkan compute/graphics driver (`driver/`, `ps5vk`). |
| **[john-tornblom · ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk)** & **[Swordpdf · PS5SX2](https://github.com/Swordpdf/PS5SX2)** | PS5 payload SDK, ELF loader ecosystem, and cross-compilation build tooling. |
| **Mesa / RADV / ACO** ([mesa3d.org](https://mesa3d.org/)) | Open-source Vulkan shader compiler (NIR / ACO) and RDNA2 Wave32/Wave64 code generation infrastructure. |
| **lsfg-vk & Eden Emulator Project** (`third_party/lsfg-vk/`) | Open-source GPL-3.0 Lossless Scaling Vulkan frame-generation backend (users generate external `lsfg.pack` or `lsfg4.pack` offline from their own DLL and install the pack under `/data/ps5-lsfg/`). |
| **AMD GPUOpen** ([gpuopen.com](https://gpuopen.com/)) | FidelityFX FSR 3.1 / FSR 4 reference architecture and open-source shaders. |
| **NVIDIA** ([github.com/NVIDIA/DLSS](https://github.com/NVIDIA/DLSS)) | Public NGX headers and original DLSS Model E / Preset K networks (never distributed by this repository; users prepare packs locally from their own files). |
| **[OptiScaler](https://github.com/optiscaler/OptiScaler) & BC-250 community** | PC/Linux RADV reference environment and validation benchmarks. |
| **[OnionHEN Mod](https://github.com/windystrife/onionhen-mod)** | Stats bar layout, group colors, value formats, and fan control conventions. |
| **DejaVu Fonts** (`third_party/dejavu-fonts/`) | In-game menu font ([license](third_party/dejavu-fonts/LICENSE)). |

---

## Upstream `ps5-vicefx` / `ps5-mvfg` & PS5 Community Contributors

The following contributors are credited in upstream **[windystrife/ps5-vicefx](https://github.com/windystrife/ps5-vicefx#contributors)** and **[Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg)** for firmware profiles, rendering, HUD protection, game patches, testing, and diagnostics:

- **Firmware, video, tools & testing:** bsk193, hadobedo, dr00tb, thenayr, dilalej, illusionyy ([PS Patch System](https://github.com/illusionyy/ps-patch-system)), matteobakalli, syedshaazam6-dev, XarquiZ, artjsalina5, unsuns06, iliyanpetevpetrov, JMUtechnologies, Alez36, Dreh42, emrankha97, Aznracer.
- **Rendering, HUD, resolution & motion:** arctco, ljk1291, VibePorter, emoose, idarius, holdmysocks, newHeath.
- **Game patches, research & diagnostics:** Lilpez ([LPZ Framegen](https://github.com/Lilpez/LPZ-Framegen)), ZiZc3 ([VI-Patch](https://github.com/ZiZc3/VI-Patch)), Roospi22, OverkillLabs3, Kemerd ([Broadside-RT](https://github.com/Kemerd/Broadside-RT)), HSgod, Eizovoid, leomars32012-cyber, TaPiOn-, Tombons.
- **Graphics settings reference:** larp / kittygasm for the settings file format and keys adopted by ViceFX.
- **Telemetry & UI:** X1NONs ([PrefBar](https://github.com/X1NONs/PrefBar)) and [OnionHEN Mod](https://github.com/windystrife/onionhen-mod).
- **PS5 scene infrastructure:** Maintainers and contributors of `kstuff`, ELF Loader, `ftpsrv`, `klog`, and `ShadowMountPlus`.

---

## Related Work

- **[dmorazasanchez · KytyPS5 Native](https://github.com/dmorazasanchez/KytyPS5-Native---BC-250-HelixSR-)** documents an independent Linux/BC-250 implementation building on Superkeka, MastaG, HelixSR, and Kyty.
- **[mateusgiordani/ps5-helixfx-packer](https://github.com/mateusgiordani/ps5-helixfx-packer)** — companion standalone BYOF pack generator and verifier for `.hxbin` / `.f4bin`.
- **[mateusgiordani/helixsr-ps5-showcase](https://github.com/mateusgiordani/helixsr-ps5-showcase)** — visual comparisons and PS5 benchmarks.

---

## License

The combined HelixFX work is **GPL-3.0-only**. See [LICENSE](LICENSE). Keep individual copyright and SPDX notices intact, including upstream GPL-3.0-or-later grants. The combined license reflects GPL-3.0-only components such as `hxk_bundle.h` and `hx_finish.inc`. The `ps5vk` driver is Copyright (C) 2026 Mihawk-99.
