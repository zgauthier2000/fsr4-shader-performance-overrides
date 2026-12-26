# Cyboman FSR 4 beta 4 for Vulkan: source (experimental)

[Back to the beta's source](../README.md)

> **Beta, not recommended to build on:** code, shaders, weights, file layout, settings and names may change or be removed without notice until it is out of beta.

**Lossy by default: the picture is not AMD's.** This is the same upscaler as the DirectX 12 beta, for Vulkan games: `amd_fidelityfx_upscaler_vk.dll`. The host source is the DX12 one;
`port.py` makes the few edits Vulkan needs, and `vk12.h` provides the small part of Direct3D 12 it uses on top of Vulkan. The shaders are the DX12 build's, converted to SPIR-V.

| File | What it is |
|---|---|
| `vk12.h` | the part of Direct3D 12 the host uses, on Vulkan |
| `port.py` | the edits to `../fsr4_lossy_beta.cpp`; stops if one no longer matches |
| `exact.inc` | Mode: Exact, run by this DLL itself (outputs up to 4K; larger outputs run the lossy passes) |
| `menu.inc`, `menu.hlsl` | the settings menu for games without OptiScaler |
| `host_crt.cpp` | C runtime functions some hosts do not offer to a loaded DLL |
| `conv.py` | DXIL to SPIR-V with [dxil-spirv](https://github.com/HansKristian-Work/dxil-spirv) (commit `85b9a2a` used here) |
| `exact_assets.tsv`, `extract_exact.py` | the exact builds' shaders are not in this folder: the script copies them out of release `dll-2026-11-22` and checks each by SHA-256 |
| `build.sh` | builds the DLL |
| [`linux/`](linux/README.md) | the native Linux library (`.so`) from the same source |
| [`pengvin/`](pengvin/README.md) | the mod that runs the DLL in PengVIn on Linux |

## Building

Build the DX12 beta first ([how](../README.md#building)); its `assets` folder is an input here.

    DXC=<DirectX shader compiler for Linux> MINGW=<llvm-mingw bin> DXIL_SPIRV=<dxil-spirv program> VKINC=<Vulkan-Headers include> \
      FFXSDK24=<FidelityFX SDK 2.4.0 Kits/FidelityFX> bash build.sh <out folder of ../build.sh> <4.1.2-exact DLL> <4.1.2l-exact DLL> <out folder>

The two exact DLLs are from release `dll-2026-11-22`: `exact` of the RX 7000 archive and `4.1.2l-exact` of the archive for RDNA 3 built-in graphics.

## What was checked

On one RX 7800 XT under Linux (Proton, Mesa RADV):

- Lossy: the same frames as the DX12 beta 4, byte for byte, in 22 of 23 test runs; the other run shows the version name in the picture. Exact: the same frames as this project's exact DX12 DLLs in 39 of 39 runs.
  For this comparison one Vulkan extension was hidden from the DX12 side (`VK_VALVE_shader_mixed_float_dot_product`): with it, the DX12 translation layer rounds one step differently (about 62 dB apart).
- The exact picture is that of AMD's DX12 DLL. AMD's own Vulkan DLL gives a slightly different picture (about 62 dB apart), so this is not byte-identical to AMD's Vulkan DLL.

Not checked: Windows, other graphics cards, and any driver other than RADV.

License: GPL-2.0-or-later for this project's parts ([LICENSE](../../../LICENSE)); parts that come from AMD are described in the release's `NOTICE.md`.
