// SPDX-License-Identifier: GPL-2.0-or-later
// menu.hlsl: the built-in menu's text panel. Cells (t18): character | color << 8 | background << 12, one uint each. Drawn over the upscaled picture (u11).
#include "font.hlsli"
ByteAddressBuffer cells : register(t18); Texture2D<float> expo : register(t6); Texture2D<float> lum : register(t17); RWTexture2D<float4> outp : register(u11);
cbuffer C : register(b0) { uint4 pos; /* x, y, scale, first cell */ uint4 dim; /* columns, rows, exposure source (0 none, 1 t6, 2 t17) */ float4 br; /* brightness, pre-exposure */ };
static const float3 INK[8] = {float3(0.93, 0.95, 0.97), float3(0.50, 0.54, 0.60), float3(1.0, 0.62, 0.10), float3(1.0, 0.16, 0.12), float3(0.35, 0.75, 1.0), float3(1, 1, 1), float3(0.35, 0.85, 0.45), float3(0, 0, 0)};
static const float3 PAPER[4] = {float3(0.018, 0.022, 0.030), float3(0.05, 0.16, 0.30), float3(0.035, 0.045, 0.062), float3(0, 0, 0)};
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    uint s = pos.z, W = (dim.x * 8 + 16) * s, H = (dim.y * 16 + 12) * s; if (id.x >= W || id.y >= H) return; int2 p = int2(id.xy / s) - int2(8, 6); float3 c = PAPER[0];
    if (all(p >= 0) && p.x < int(dim.x * 8) && p.y < int(dim.y * 16)) { uint v = cells.Load(4 * (pos.w + (uint(p.y) / 16) * dim.x + uint(p.x) / 8)), ch = v & 255; c = PAPER[(v >> 12) & 3];
        if (ch >= 32 && ch < 127) { uint r = uint(p.y) % 16, b = uint(p.x) % 8, g = FONT[(ch - 32) * 4 + r / 4] >> ((r % 4) * 8); if ((g >> b) & 1) c = INK[(v >> 8) & 7]; } }
    else if (id.x < s || id.y < s || id.x >= W - s || id.y >= H - s) c = INK[4] * 0.5;
    float e = dim.z == 1 ? expo.Load(int3(0, 0, 0)) : dim.z == 2 ? lum.Load(int3(0, 0, 0)) : 1.0; if (!(e > 1e-6) || !(e < 1e6)) e = 1.0;
    outp[pos.xy + id.xy] = float4(c * (br.x * (dim.z ? br.y / e : 1.0)), 1.0);
}
