# Cyboman FSR 4 beta 4: source

[Back to the front page](../../README.md)

> **Beta, not recommended to build on:** please do not base other projects on it. Code, shaders, weights, file layout, settings and names may change or be removed without notice until it is out of beta.

**Lossy: the picture is not AMD's.** AMD's own FSR 4.1.2 Full / 4.1.2 Lite network (no retraining) runs on a smaller grid (by default the output size divided by 3),
and a full-size final pass written by this project makes the output. Frame skip is available and off by default. The release page lists what is measured and the
known issues. Earlier betas' source is in this branch's history (beta 1: commit `d2d47ac`, beta 2: commit `b4523bd`, beta 3: commit `7f6b851`).

| File | What it is |
|---|---|
| `fsr4_lossy_beta.cpp` | the DLL: FidelityFX API, resources, all passes, the OptiScaler tab and ASI plugin form; runs the exact DLL next to it for what it does not handle |
| `beta2/capture.inc`, `beta2/gpupack_dxil.h` | CyboCap's capture (a developer tool, off by default), from this project's author's CyboCap (GPL-2.0-or-later); `gpupack_dxil.h` is its compiled packing shader, source in CyboCap's repository |
| `beta2/summary.inc` | the tab's "Active settings" list |
| `beta2/fsr4preset.inc` | lets OptiScaler's FSR4 Preset hook find a preset function in this DLL (the beta reports the preset and does not use it) |
| `shaders/` | this project's HLSL: tone mapping, the network's last layers on the smaller grid (`heads_*`, which hold AMD's network weights as constants), the final pass, the skipped-frame passes, the motion conversions for display-resolution and jitter-cancelled motion vectors (`motion_*`), the deep network passes split for small sizes (`deep*`) and the overlay text |
| `prepass/` | this project's rewritten prepass, compiled (unchanged since beta 1; missing from the beta 1 to 3 commits by mistake, so those could not be built from this branch alone) |
| `assets.tsv`, `extract_assets.py` | AMD's unmodified shaders and weights are not in this folder: the script copies them out of two DLLs and checks each by SHA-256 |
| `order.txt`, `build.sh` | builds the DLL; `build.sh` lists every shader with its compile options |
| `optiscaler_plugin.h` | OptiScaler's plugin header, MIT, unchanged |
| [`vulkan/`](vulkan/README.md) | the Vulkan build (experimental): the same source on a small Vulkan layer, with its own in-game menu |

## Building

    DXC=<DirectX shader compiler for Linux> MINGW=<llvm-mingw bin> FFXSDK=<FidelityFX SDK 2.3.0 Kits/FidelityFX> \
      bash build.sh <AMD's FSR 4.1.1 DLL> <this project's 4.1.2l-exact DLL> <out folder>

AMD's DLL is `amd_fidelityfx_upscaler_dx12.dll` 4.1.1.2740 of FidelityFX SDK 2.3.0; the Lite DLL is `4.1.2l-exact` of release `dll-2026-11-22`, archive
`igpu-cyboman-rdna3`. The script also writes `cyboman.asi`, the same file for the ASI plugin install. With the compiler versions used here the result equals
the released DLL except for the link time in its header (2 bytes in our check).

License: GPL-2.0-or-later for this project's parts ([LICENSE](../../LICENSE)); parts that come from AMD are described in the release's `NOTICE.md`.
