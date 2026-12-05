// MVD (2026-12-04): display-resolution motion vectors (context flag 0x2) -> a render-size motion texture the beta's passes read as usual:
// nearest output pixel to each render pixel's center, scaled from output to render pixels (as tools/clip2rig made the upb_ Wukong scenes)
Texture2D<float2> tMV : register(t1); RWTexture2D<float2> uM : register(u0);
cbuffer CB : register(b1) { float4 c0, c1, c2, c3; uint4 c4; float4 c5; float4 c6, c7, c8; };      // c4 = out w, out h, reset, render w; c5.x = asuint(render h)
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  uint rw = c4.w, rh = asuint(c5.x); if (id.x >= rw || id.y >= rh) return;
  float2 o = float2(c4.xy), r = float2(rw, rh);
  int2 p = clamp(int2((float2(id.xy) + 0.5) * o / r), int2(0, 0), int2(c4.xy) - 1);
  uM[id.xy] = tMV.Load(int3(p, 0)).xy * (r / o); }
