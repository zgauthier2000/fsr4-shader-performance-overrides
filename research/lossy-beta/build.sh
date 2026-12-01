#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
#
# build.sh <AMD FSR 4.1.1 DLL> <4.1.2l-exact DLL> <out dir> : builds amd_fidelityfx_upscaler_dx12.dll of the lossy beta.
# Needs: DXC=<folder of the DirectX shader compiler for Linux>, MINGW=<llvm-mingw bin folder>, FFXSDK=<FidelityFX SDK 2.3.0 Kits/FidelityFX>, Python 3.
set -eu -o pipefail
here=$(cd "$(dirname "$0")" && pwd); out=$(mkdir -p "$3" && cd "$3" && pwd); a=$out/assets; mkdir -p "$a"
python3 "$here/extract_assets.py" "$1" "$2" "$a"
cp "$here"/prepass/*.dxil "$a/"
dxc() { LD_LIBRARY_PATH=$DXC/lib "$DXC/bin/dxc" -E main -HV 2021 -O3 "$@" > "$out/dxc.log" 2>&1 || { cat "$out/dxc.log"; exit 1; }; }
s=$here/shaders
dxc -T cs_6_4 -Fo "$a/T.dxil" "$s/tonemap.hlsl"
dxc -T cs_6_4 -D D5 -Fo "$a/F_d5.dxil" "$s/final.hlsl"
dxc -T cs_6_4 -D PT -D D5 -Fo "$a/F_ptd.dxil" "$s/final_pretonemapped.hlsl"
dxc -T cs_6_4 -Fo "$a/F.dxil" "$s/final_up.hlsl"
dxc -T cs_6_4 -D FAST -Fo "$a/F_fast.dxil" "$s/final_up.hlsl"
dxc -T cs_6_4 -D D5 -Fo "$a/Fk_d5.dxil" "$s/final_skipped.hlsl"
dxc -T cs_6_4 -D PT -D D5 -Fo "$a/Fk_ptd.dxil" "$s/final_skipped.hlsl"
dxc -T cs_6_4 -D D5 -Fo "$a/FW_d5.dxil" "$s/features_skipped.hlsl"
dxc -T cs_6_4 -Fo "$a/H_lite.dxil" "$s/heads_lite.hlsl"
dxc -T cs_6_4 -Fo "$a/H_reg.dxil" "$s/heads_412.hlsl"
dxc -T cs_6_4 -Fo "$a/H_up.dxil" "$s/heads_412_up.hlsl"
dxc -T cs_6_6 -enable-16bit-types -D S=4 -Fo "$a/d6.dxil" "$s/deep6.hlsl"
for p in 7 8 9; do dxc -T cs_6_6 -enable-16bit-types -D S=2 -D PASS=$p -Fo "$a/d$p.dxil" "$s/deep789.hlsl"; done
S=$out/assets.s; i=0; tab=""; echo '  .section .rdata,"dr"' > "$S"
while read -r f; do
  [ -s "$a/$f" ] || { echo "missing $f"; exit 1; }
  printf '  .p2align 4\nA%d:\n  .incbin "%s"\nE%d:\nN%d: .asciz "%s"\n' $i "$a/$f" $i $i "$f" >> "$S"; tab+="  .quad N$i, A$i, E$i"$'\n'; i=$((i+1))
done < "$here/order.txt"
printf '  .p2align 4\n  .globl nsassets\nnsassets:\n%s  .quad 0, 0, 0\n' "$tab" >> "$S"
"$MINGW/x86_64-w64-mingw32-clang" -c "$S" -o "$out/assets.o"
"$MINGW/x86_64-w64-mingw32-clang++" -O2 -s -std=c++17 -shared -static -DVNAME='"4.1.2-lossy-beta1-cyboman"' -I"$here" -I"$FFXSDK/api/include" -I"$FFXSDK/api/include/dx12" -I"$FFXSDK/upscalers/include" \
  -o "$out/amd_fidelityfx_upscaler_dx12.dll" "$here/fsr4_lossy_beta.cpp" "$out/assets.o" -ld3d12 -ldxguid -luser32
echo "$i pieces embedded: $out/amd_fidelityfx_upscaler_dx12.dll"
