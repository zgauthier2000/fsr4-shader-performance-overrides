// MVJ (2026-12-05, context flag 0x4 = motion vectors with the jitter left in, Death Stranding 2): render-size corrected motion the beta's passes read as usual (set 8, RG32F):
// the game's motion minus (previous jitter - current jitter) / motionVectorScale (c3.zw = frame constants 14-15, where AMD's own flag-4 prepass reads the same correction;
// convention measured 12-05 on AMD's DLL: jittered = clean + (prevJ - J) in render pixels, 57 / 51 dB vs 46 / 40 for the next form)
Texture2D<float2> tMV : register(t1); RWTexture2D<float2> uM : register(u0);
cbuffer CB : register(b1) { float4 c0, c1, c2, c3; uint4 c4; float4 c5; float4 c6, c7, c8; };      // c4 = out w, out h, reset, render w; c5.x = asuint(render h)
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint rw = c4.w, rh = asuint(c5.x); if (id.x >= rw || id.y >= rh) return;
  uM[id.xy] = tMV.Load(int3(id.xy, 0)).xy - c3.zw; }
