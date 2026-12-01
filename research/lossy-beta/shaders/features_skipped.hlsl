// SPDX-License-Identifier: GPL-2.0-or-later
// BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
// feature memory of a skipped frame: moved along this frame's motion on the network's input grid (2 gw x 2 gh); outside the frame 0
Texture2D<float2> tMV : register(t1); Texture2D<float> tDepth : register(t2); Texture2D<float4> tFeat : register(t4); RWTexture2D<unorm float4> outF : register(u6); SamplerState smp : register(s0);
cbuffer CB : register(b1) { float4 c0, c1, c2, c3; uint4 c4; float4 c5; float4 c6, c7, c8; };      // c4 = grid w, h, reset, render w; c5.x = asfloat(render h)
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  if (id.x >= c4.x || id.y >= c4.y) return; float2 OUTS = float2(c4.xy); int2 RDi = int2(c4.w, asint(c5.x)); float2 S = float2(RDi) / OUTS, X = float2(id.xy), bs = S * 0.5 - 0.5;
  int2 rm = int2(round(bs + S * (X - 1.0))), r0 = int2(round(bs + S * X)), rp = int2(round(bs + S * (X + 1.0))), bp = r0; float best = tDepth.Load(int3(r0, 0)); bool inv = c8.x != 0.0;
#ifdef D5
  int2 lo = min(rm, r0), hi = max(rp, r0); [unroll] for (int a = 0; a < 2; a++) [unroll] for (int b = 0; b < 2; b++) { int2 t = int2(a == 0 ? lo.x : hi.x, b == 0 ? lo.y : hi.y); float dd = tDepth.Load(int3(t, 0)); if (inv ? dd > best : dd < best) { best = dd; bp = t; } }
#else
  { int3 xs = int3(rm.x, r0.x, rp.x), ys = int3(rm.y, r0.y, rp.y); [unroll] for (int a = 0; a < 3; a++) [unroll] for (int b = 0; b < 3; b++) { if (a == 1 && b == 1) continue; int2 t = int2(xs[a], ys[b]); float dd = tDepth.Load(int3(t, 0)); if (inv ? dd > best : dd < best) { best = dd; bp = t; } } }
#endif
  float2 mv = tMV.Load(int3(bp, 0)).xy * c2.xy; bool ok = !(any(isnan(mv)) || any(isinf(mv)) || any(mv > 1e6)); if (!ok) mv = 0.0; float2 hp = mv * OUTS + X; bool inside = ok && all(hp >= 0.0) && all(hp <= OUTS - 1.0);
  outF[id.xy] = inside ? tFeat.SampleLevel(smp, (hp + 0.5) / OUTS, 0.0) : 0.0;
}
