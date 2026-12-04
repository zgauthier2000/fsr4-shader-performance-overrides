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
  bool cov = false;
#if defined(UFF) && !defined(UFFM)
#define UFFM 1.5      // (12-04) fill step margin past the strip, grid px (f1 1.5, f2 3.0)
#endif
#if defined(UFF)
  float2 hm = 0.0, fp = hp; bool fok = false;      // (12-04) UFF: occluder motion of the first hit; where the fill is read from
#endif
#if defined(UFM2)
  int nhit = 0;
#endif
#ifdef UF
  if (inside) { int2 mxr = RDi - 1; float dX = tDepth.Load(int3(bp, 0));
    [unroll] for (int c = 0; c < 5; c++) { float R = 8.0 * OUTS.x / max(3840.0, 1.0); R = max(R, 2.0); int e = (c - 1) & 3; float2 o = c == 0 ? float2(0.0, 0.0) : e == 0 ? float2(R, 0.0) : e == 1 ? float2(-R, 0.0) : e == 2 ? float2(0.0, R) : float2(0.0, -R);
      float2 src = (c == 0 ? hp : X + o); float2 m2 = tMV.Load(int3(clamp(int2(round(bs + S * src)), 0, mxr), 0)).xy * c2.xy; if (any(abs((m2 - mv) * OUTS) > 0.5 * OUTS.x / 3840.0)) {
        int2 qt = int2(round(bs + S * (hp - m2 * OUTS)));
        if (all(qt >= 0) && all(qt <= mxr)) { float2 m3 = tMV.Load(int3(qt, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qt, 0)); bool nr = inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02; 
#if defined(UFM2)
          { bool hit = nr && all(abs((m3 - m2) * OUTS) <= 0.5 * OUTS.x / 3840.0); nhit += hit ? 1 : 0; }
#elif defined(UFF)
          { bool hit = nr && all(abs((m3 - m2) * OUTS) <= 0.5 * OUTS.x / 3840.0); if (hit && !cov) hm = m2; cov = cov || hit; }
#else
          cov = cov || (nr && all(abs((m3 - m2) * OUTS) <= 0.5 * OUTS.x / 3840.0));
#endif
        } } }
#if defined(UFF)
    // (12-04, plate effect 2) instead of clearing: read the memory from just past the uncovered strip (strip width = the occluder's motion relative to
    // this pixel), on whichever side was NOT covered by the occluder in the previous frame (same test as above); neither side free -> cleared as before
    if (cov) { float2 rel = (hm - mv) * OUTS; float L = length(rel); float2 st = rel * ((L + UFFM) / max(L, 1e-3));
      [unroll] for (int k = 0; k < 2; k++) { float2 p = hp + (k == 0 ? st : -st);
        if (!fok && all(p >= 0.0) && all(p <= OUTS - 1.0)) { int2 qt = int2(round(bs + S * (p - hm * OUTS))); bool occ = false;
          if (all(qt >= 0) && all(qt <= mxr)) { float2 m3 = tMV.Load(int3(qt, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qt, 0)); occ = (inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02) && all(abs((m3 - hm) * OUTS) <= 0.5 * OUTS.x / 3840.0); }
          if (!occ) { fp = p; fok = true; } } } }
#endif
  }
#if defined(UFM2)
  cov = nhit >= 2;      // (12-03) M2: clear only when at least two of the five candidate motions say "this cell was covered" (one alone over-cleared at Performance)
#endif
#endif
#if defined(UFF)
  outF[id.xy] = inside && (!cov || fok) ? tFeat.SampleLevel(smp, (fp + 0.5) / OUTS, 0.0) : 0.0;
#elif defined(UFM1)
  outF[id.xy] = inside ? tFeat.SampleLevel(smp, (hp + 0.5) / OUTS, 0.0) * (cov ? 0.5 : 1.0) : 0.0;      // (12-03) M1: halve the memory where uncovered instead of clearing it
#else
  outF[id.xy] = inside && !cov ? tFeat.SampleLevel(smp, (hp + 0.5) / OUTS, 0.0) : 0.0;
#endif
}
