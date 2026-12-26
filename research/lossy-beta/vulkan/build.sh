#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# BETA: code, shaders, weights, file layout, settings and names may still change until it is out of beta.
#
# build.sh <build folder of ../build.sh> <4.1.2-exact DLL, RX 7000 build> <4.1.2l-exact DLL> <out dir>: builds amd_fidelityfx_upscaler_vk.dll (Vulkan) of Cyboman FSR 4 beta 4.
# Run ../build.sh first: its assets folder holds the beta's shaders and weights. Needs, besides its tools: DXIL_SPIRV=<the dxil-spirv program>, VKINC=<Vulkan-Headers include folder>,
# FFXSDK24=<FidelityFX SDK 2.4.0 Kits/FidelityFX>, SPIRV-Tools (spirv-dis, spirv-as, spirv-val) and Python 3.
set -eu -o pipefail
here=$(cd "$(dirname "$0")" && pwd); up=$here/..; A=$(cd "$1/assets" && pwd); out=$(mkdir -p "$4" && cd "$4" && pwd); export DXC DXIL_SPIRV
mkdir -p "$out/dx" "$out/exact_dx" "$out/menu_dx" "$out/inc"
while read -r f; do cp "$A/$f" "$out/dx/"; done < "$up/order.txt"
python3 "$here/extract_exact.py" "$2" "$3" "$out/exact_dx"
LD_LIBRARY_PATH=$DXC/lib "$DXC/bin/dxc" -T cs_6_4 -E main -HV 2021 -O3 -I "$up/shaders" -Fo "$out/menu_dx/MENU.dxil" "$here/menu.hlsl"
python3 "$here/conv.py" "$out/dx" "$out/spv"; python3 "$here/conv.py" "$out/exact_dx" "$out/exact_spv"; python3 "$here/conv.py" "$out/menu_dx" "$out/menu_spv"
python3 "$here/port.py" "$up/fsr4_lossy_beta.cpp" "$out/cyboman_vk.cpp"
printf 'LIBRARY vulkan-1.dll\nEXPORTS\nvkGetPhysicalDeviceMemoryProperties\nvkGetPhysicalDeviceProperties2\n' > "$out/vk.def"; "$MINGW/x86_64-w64-mingw32-dlltool" -d "$out/vk.def" -l "$out/libvk1.a"
{ cat "$up/order.txt"; (cd "$out/exact_dx" && LC_ALL=C ls *.dxil); echo MENU.dxil; } > "$out/order.txt"
S=$out/assets.s; i=0; tab=""; declare -A seen; echo '  .section .rdata,"dr"' > "$S"      # the same content is stored once
while read -r f; do
  p=""; for d in spv exact_spv menu_spv; do [ -s "$out/$d/$f" ] && { p=$out/$d/$f; break; }; done; [ -n "$p" ] || { echo "missing $f"; exit 1; }
  h=$(sha256sum < "$p" | cut -c1-64); if [ -z "${seen[$h]:-}" ]; then seen[$h]=$i; printf '  .p2align 4\nA%d:\n  .incbin "%s"\nE%d:\n' $i "$p" $i >> "$S"; fi
  printf 'N%d: .asciz "%s"\n' $i "$f" >> "$S"; j=${seen[$h]}; tab+="  .quad N$i, A$j, E$j"$'\n'; i=$((i+1))
done < "$out/order.txt"
printf '  .p2align 4\n  .globl nsassets\nnsassets:\n%s  .quad 0, 0, 0\n' "$tab" >> "$S"
"$MINGW/x86_64-w64-mingw32-clang" -c "$S" -o "$out/assets.o"
ln -sfn "$VKINC/vulkan" "$out/inc/vulkan"; ln -sfn "$VKINC/vk_video" "$out/inc/vk_video"
"$MINGW/x86_64-w64-mingw32-clang++" -O2 -s -std=c++17 -shared -static -DVKB -DVNAME='"4.1.2-beta4vk-cyboman"' -DANYR -I"$here" -I"$up" -I"$out/inc" -I"$FFXSDK24/api/include" -I"$FFXSDK24/upscalers/include" \
  -o "$out/amd_fidelityfx_upscaler_vk.dll" "$out/cyboman_vk.cpp" "$here/host_crt.cpp" "$out/assets.o" -L"$out" -lvk1 -luser32
echo "$i pieces embedded: $out/amd_fidelityfx_upscaler_vk.dll"
