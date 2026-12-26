# Cyboman FSR 4 beta 4, native Linux library: source (experimental)

[Back to the Vulkan build](../README.md)

`amd_fidelityfx_upscaler_vk.so`: the Vulkan beta as a native Linux library, for programs that load a file of that name with the FidelityFX API. It is the same source as the
Windows Vulkan DLL; the files here stand in for the few Windows calls it makes. **Lossy by default: the picture is not AMD's.**

| File | What it is |
|---|---|
| `windows.h`, `d3d12.h`, `dxgi1_6.h` | the Windows calls and Direct3D types the host uses, on Linux |
| `port_linux.py` | the edits to the source made by `../port.py`; stops if one no longer matches |
| `input.cpp` | keyboard and game pad for the built-in menu, and writing the settings file |
| `vkload.cpp`, `exports.map` | the Vulkan loader's two functions the host needs; the five exported functions |
| `build.sh` | builds the library |

## Building

Build the DX12 beta and the Vulkan DLL first ([how](../README.md#building)); the Vulkan build's output folder is the input here.

    ZIG="python3 -m ziglang" DXHEADERS=<DirectX-Headers include> FFXSDK24=<FidelityFX SDK 2.4.0 Kits/FidelityFX> bash build.sh <out folder of ../build.sh> <out folder>

[DirectX-Headers](https://github.com/microsoft/DirectX-Headers) is Microsoft's (MIT); commit `364a2f4` and ziglang 0.17.1 were used here.

## What was checked

On one RX 7800 XT with Mesa RADV, with this project's own test program: the same frames as the released Vulkan DLL, byte for byte, in 61 of 62 test runs (the other run shows the
word "Wine" in the picture on the DLL's side). Not checked: any game, the Steam Deck, other graphics cards and drivers.

License: GPL-2.0-or-later for this project's parts ([LICENSE](../../../../LICENSE)); parts that come from AMD are described in the release's `NOTICE.md`.
