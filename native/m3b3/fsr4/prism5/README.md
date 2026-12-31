# Prism5's FSR 3.1.6 upscaler shaders

Five compute shaders from [Prism5](https://github.com/HSgod/Prism5) 0.2.0-alpha build 005 (commit `a55a618`,
`third_party/shaders/`), with local changes listed below. `../prism5_fsr31.inc` runs them in HelixFX's compute
chain and `../gen_prism5_fsr31.sh` packs them into `../prism5_fsr31_spv.h`. All five are FP32 and come with no weights
and no binary.

Applied the Oberon FP32 optimization `01-fsr31.patch` to upscale and RCAS (byte-identical output in the BC-250 comparison).

| Shader | License | Attribution |
|---|---|---|
| `opti_exp.comp` | GPL-3.0-or-later | Prism5, adapted from `windystrife/ps5-vicefx` (`f4_exp.comp`) |
| `opti_fsr31_prepare.comp` | MIT | AMD FidelityFX SDK 2.4.0 FSR 3.1.6 (`7539ae8b`); HSgod & Prism5 Contributors |
| `opti_fsr31_reactivity.comp` | MIT | AMD FidelityFX SDK 2.4.0 FSR 3.1.6 (`7539ae8b`); HSgod & Prism5 Contributors |
| `opti_fsr31_upscale.comp` | MIT | AMD FidelityFX SDK 2.4.0 FSR 3.1.6 (`7539ae8b`); HSgod & Prism5 Contributors |
| `opti_rcas.comp` | GPL-3.0-or-later, with AMD's MIT RCAS | AMD FidelityFX SDK 2.4.0 (`7539ae8b`) and `windystrife/ps5-vicefx` (`f4_rcas.comp`) |

## License of the MIT files

```text
Copyright (C) 2026 Advanced Micro Devices, Inc.
Copyright (C) 2026 HSgod & Prism5 Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```
