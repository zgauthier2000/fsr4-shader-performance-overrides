// OV.hlsl (beta 2 overlay text): draws up to 8 lines of text in a dark box into the output (u11 of set 7, same root signature as the sharpening pass).
// hdr.x, hdr.y = top-left pixel; hdr.z = scale | columns << 8 | lines << 16 | (red line + 1) << 24 (12-04: the fallback reason, red and bold); hdr.w = text brightness (float bits). txt: characters, one byte each, row-major (lines x columns).
#include "font.hlsli"
RWTexture2D<float4> outp : register(u11);
cbuffer C : register(b0) { uint4 hdr; uint4 txt[31]; };
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    uint sc = hdr.z & 255, cols = (hdr.z >> 8) & 255, lines = (hdr.z >> 16) & 255; uint W = (cols * 8 + 6) * sc, H = (lines * 16 + 6) * sc;
    if (id.x >= W || id.y >= H) return;
    uint px = id.x / sc, py = id.y / sc; float on = 0.0; uint red = hdr.z >> 24; bool rl = false;
    if (px >= 3 && py >= 3) {
        uint cx = (px - 3) / 8, cy = (py - 3) / 16;
        if (cx < cols && cy < lines) {
            uint i = cy * cols + cx; uint4 q = txt[i >> 4]; uint wd = (i >> 2) & 3; uint w = wd == 0 ? q.x : wd == 1 ? q.y : wd == 2 ? q.z : q.w; uint ch = (w >> ((i & 3) * 8)) & 255;
            rl = red != 0 && cy == red - 1;
            if (ch >= 32 && ch < 127) { uint r = (py - 3) % 16, b = (px - 3) % 8; uint g = FONT[(ch - 32) * 4 + r / 4] >> ((r % 4) * 8); on = (float)((g >> b) & 1); if (rl && b > 0) on = max(on, (float)((g >> (b - 1)) & 1)); }      // red line: bold = each pixel also one to the right
        }
    }
    float v = on * asfloat(hdr.w); outp[uint2(hdr.x, hdr.y) + id.xy] = rl ? float4(v, 0.0, 0.0, 1.0) : float4(v, v, v, 1.0);
}
