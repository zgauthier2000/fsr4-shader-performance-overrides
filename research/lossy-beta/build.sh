#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# BETA: code, shaders, weights, file layout, settings and names may still change until it is out of beta.
#
# build.sh <AMD FSR 4.1.1 DLL> <4.1.2l-exact DLL> <out dir> : builds amd_fidelityfx_upscaler_dx12.dll of Cyboman FSR 4 beta 4 (cyboman.asi is the same file).
# Needs: DXC=<folder of the DirectX shader compiler for Linux>, MINGW=<llvm-mingw bin folder>, FFXSDK=<FidelityFX SDK 2.3.0 Kits/FidelityFX>, Python 3.
set -eu -o pipefail
here=$(cd "$(dirname "$0")" && pwd); out=$(mkdir -p "$3" && cd "$3" && pwd); a=$out/assets; mkdir -p "$a"
python3 "$here/extract_assets.py" "$1" "$2" "$a"
cp "$here"/prepass/*.dxil "$a/"
s=$here/shaders
dxc() { local t=$1 o=$2 f=$3; shift 3; (cd "$s" && LD_LIBRARY_PATH=$DXC/lib "$DXC/bin/dxc" -T "$t" -E main -HV 2021 -O3 "$@" -Fo "$a/$o" "$s/$f") > "$out/dxc.log" 2>&1 || { cat "$out/dxc.log"; exit 1; }; }
# (2026-12-22) THINL TLLONG: thin-line exception to the 4K motion history clamp (thin wires keep their brightness while panning)
K="-D U1 -D HSCB -D SMP -D SMPUP -D SMPHALF -D RMASK -D G1 -D G1H -D EDGEH"      # skipped-frame pass: ghost fix, particle rule, rule bits, plate fix, edge history
for nl in "" NL; do n=${nl:+-D NL}      # NL: non-linear color input (color used as is)
  dxc cs_6_4 T${nl:+_nl}.dxil tonemap.hlsl $n
  for dm in "" DM; do x=${nl:+_nl}${dm:+_dm}; m=${dm:+-D DMVF_A}      # DMVF_A: display-resolution motion vectors, read at each output pixel
    dxc cs_6_4 F_d5$x.dxil final.hlsl -D D5 -D HSCB -D EDGEH -D THINL -D TLLONG $n $m
    dxc cs_6_4 F_ptd$x.dxil final.hlsl -D PT -D D5 -D HSCB -D EDGEH -D THINL -D TLLONG $n $m
    dxc cs_6_4 F_fast$x.dxil final_up.hlsl -D FAST -D HSCB -D EDGEH $n $m
    dxc cs_6_4 F$x.dxil final_up.hlsl -D HSCB -D EDGEH $n $m
    dxc cs_6_4 Fk_d5$x.dxil final_skipped.hlsl -D D5 $K -D THINL -D TLLONG $n $m
    dxc cs_6_4 Fk_ptd$x.dxil final_skipped.hlsl -D PT -D D5 $K -D THINL -D TLLONG $n $m
  done
done
dxc cs_6_4 MVD.dxil motion_display.hlsl      # display-resolution motion -> render-size motion
dxc cs_6_4 MVJ.dxil motion_jitter.hlsl       # jitter-cancelled motion -> the motion the passes expect
dxc cs_6_4 FW_d5.dxil features_skipped.hlsl -D D5 -D UF -D UFF
dxc cs_6_4 H_lite.dxil heads_lite.hlsl
dxc cs_6_4 H_lite_up.dxil heads_lite_up.hlsl
dxc cs_6_4 H_reg.dxil heads_412.hlsl
dxc cs_6_4 H_up.dxil heads_412_up.hlsl
dxc cs_6_4 OV.dxil overlay.hlsl
dxc cs_6_6 d6.dxil deep6.hlsl -enable-16bit-types -D S=4
for p in 7 8 9; do dxc cs_6_6 d$p.dxil deep789.hlsl -enable-16bit-types -D S=2 -D PASS=$p; done
S=$out/assets.s; i=0; tab=""; echo '  .section .rdata,"dr"' > "$S"
while read -r f; do
  [ -s "$a/$f" ] || { echo "missing $f"; exit 1; }
  printf '  .p2align 4\nA%d:\n  .incbin "%s"\nE%d:\nN%d: .asciz "%s"\n' $i "$a/$f" $i $i "$f" >> "$S"; tab+="  .quad N$i, A$i, E$i"$'\n'; i=$((i+1))
done < "$here/order.txt"
printf '  .p2align 4\n  .globl nsassets\nnsassets:\n%s  .quad 0, 0, 0\n' "$tab" >> "$S"
"$MINGW/x86_64-w64-mingw32-clang" -c "$S" -o "$out/assets.o"
"$MINGW/x86_64-w64-mingw32-clang++" -O2 -s -std=c++17 -shared -static -DVNAME='"4.1.2-beta4-cyboman"' -DCYBOCAP -DANYR -I"$here" -I"$FFXSDK/api/include" -I"$FFXSDK/api/include/dx12" -I"$FFXSDK/upscalers/include" \
  -o "$out/amd_fidelityfx_upscaler_dx12.dll" "$here/fsr4_lossy_beta.cpp" "$out/assets.o" -ld3d12 -ldxguid -luser32
cp "$out/amd_fidelityfx_upscaler_dx12.dll" "$out/cyboman.asi"
echo "$i pieces embedded: $out/amd_fidelityfx_upscaler_dx12.dll (+ cyboman.asi, the same file)"
