# The PengVIn mod: source

[Back to the Vulkan build](../README.md)

`cyboman_fsr.c` lets an unmodified PengVIn (0.3.2) run the Vulkan DLL. PengVIn checks its AMD DLL's SHA-256 at every start, then loads mods, then opens the DLL; the mod puts our DLL
in place between those steps and puts AMD's file back once ours is loaded. `pengvin_mod.h` is PengVIn's mod header (MIT license, unchanged).

    gcc -std=c11 -O2 -shared -fPIC -fvisibility=hidden -o libcyboman_fsr.so cyboman_fsr.c

The mod folder holds `libcyboman_fsr.so`, `mod.toml`, the Vulkan DLL and `cyboman-fsr4.ini`.
