#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# BETA: code, shaders, weights, file layout, settings and names may still change until it is out of beta.
#
# build.sh <build folder of ../build.sh> <out dir>: builds amd_fidelityfx_upscaler_vk.so (native Linux) of Cyboman FSR 4 beta 4. Run ../../build.sh and ../build.sh first.
# Needs: ZIG=<zig, e.g. "python3 -m ziglang" from the PyPI package ziglang>, clang (assembles the shaders into an object), DXHEADERS=<Microsoft's DirectX-Headers include folder>,
# FFXSDK24=<FidelityFX SDK 2.4.0 Kits/FidelityFX>, Python 3.
set -eu -o pipefail
here=$(cd "$(dirname "$0")" && pwd); vk=$here/..; up=$here/../..; B=$(cd "$1" && pwd); out=$(mkdir -p "$2" && cd "$2" && pwd)
CXX=($ZIG c++ -target x86_64-linux-gnu.2.31 -mcpu=x86_64_v2)      # runs on glibc 2.31 and newer
F=(-std=c++17 -O2 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -fno-c++-static-destructors -fno-sanitize=undefined -DVKB -DVNAME='"4.1.2-beta4vk-cyboman"' -DANYR
  -I"$out" -I"$here" -I"$vk" -I"$up" -I"$B/inc" -I"$DXHEADERS" -I"$DXHEADERS/wsl/stubs" -I"$DXHEADERS/directx" -I"$FFXSDK24/api/include" -I"$FFXSDK24/upscalers/include")
python3 "$here/port_linux.py" "$B/cyboman_vk.cpp" "$out/cy.cpp" "$vk/menu.inc" "$out/menu_linux.inc"
sed -e 's/\.section \.rdata,"dr"/.section .data.rel.ro,"aw"/' -e 's/^  \.globl nsassets/  .globl nsassets\n  .hidden nsassets/' "$B/assets.s" > "$out/assets.s"; echo '  .section .note.GNU-stack,"",@progbits' >> "$out/assets.s"
"${CXX[@]}" "${F[@]}" -w -c -o "$out/cy.o" "$out/cy.cpp"
"${CXX[@]}" -O2 -fPIC -fvisibility=hidden -I"$B/inc" -c -o "$out/vkload.o" "$here/vkload.cpp"
"${CXX[@]}" -std=c++17 -O2 -fPIC -fvisibility=hidden -fno-c++-static-destructors -c -o "$out/input.o" "$here/input.cpp"
clang -c -o "$out/assets.o" "$out/assets.s"
"${CXX[@]}" -shared -Wl,--version-script="$here/exports.map" -Wl,-z,nodelete -Wl,-z,defs -Wl,-soname,amd_fidelityfx_upscaler_vk.so -s -o "$out/amd_fidelityfx_upscaler_vk.so" \
  "$out/cy.o" "$out/vkload.o" "$out/input.o" "$out/assets.o" -ldl -lpthread
echo "built: $out/amd_fidelityfx_upscaler_vk.so"
