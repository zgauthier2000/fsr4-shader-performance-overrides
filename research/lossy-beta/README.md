# FSR 4 lossy beta: source

[Back to the front page](../../README.md)

> **Beta: not recommended to build on.** Developers: please do not base other projects on this beta. Its code, shaders, weights, file layout, settings and names may
> change or be removed without notice until it is out of beta. Please wait for the stable release.

**Lossy: the picture is not AMD's.** AMD's own FSR 4.1.2 / 4.1.2 Lite network (no retraining) runs on a smaller grid every frame (by default the output size divided by 3;
Lite at up to 1920 wide: divided by 2.75), and a full-size final pass written by this project makes the output. Frame skip is available and off by default.
The release page lists what is measured and the known issues.

| File | What it is |
|---|---|
| `fsr4_lossy_beta.cpp` | the DLL: FidelityFX API, resources, all passes, the OptiScaler tab; runs the exact DLL next to it for what it does not handle |
| `shaders/` | this project's HLSL: tone mapping, the network's last layers on the smaller grid (`heads_*`, which hold AMD's network weights as constants), the final pass, the skipped-frame passes, and the deep network passes split for small sizes (`deep*`) |
| `prepass/` | this project's rewritten prepass, compiled (same files as in its earlier exact sets; also beta, also not to build on) |
| `assets.tsv`, `extract_assets.py` | AMD's unmodified shaders and weights are not in this folder: the script copies them out of two DLLs and checks each by SHA-256 |
| `order.txt`, `build.sh` | builds the DLL |
| `optiscaler_plugin.h` | OptiScaler's plugin header, MIT, unchanged |

## Building

    DXC=<DirectX shader compiler for Linux> MINGW=<llvm-mingw bin> FFXSDK=<FidelityFX SDK 2.3.0 Kits/FidelityFX> \
      bash build.sh <AMD's FSR 4.1.1 DLL> <this project's 4.1.2l-exact DLL> <out folder>

AMD's DLL is `amd_fidelityfx_upscaler_dx12.dll` 4.1.1.2740 of FidelityFX SDK 2.3.0; the Lite DLL is `4.1.2l-exact` of release `dll-2026-11-22`, archive
`igpu-cyboman-rdna3`. With the compiler versions used here the result equals the released DLL except for the link time in its header (2 bytes in our check).

License: GPL-2.0-or-later for this project's parts ([LICENSE](../../LICENSE)); parts that come from AMD are described in the release's `NOTICE.md`.
