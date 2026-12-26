// (2026-12-05) QW on by default: tap weights from per-row / per-column terms, 2x2 weights separable. -D NOQW = the earlier form.
#ifndef NOQW
#define QW
#endif
// generated from F_s4.hlsl by mkfk.py: the final pass of a SKIPPED frame
Texture2D<float4> tHist : register(t0); Texture2D<float2> tMV : register(t1);
#if defined(DMVF_A) || defined(DMVF_B)
Texture2D<float2> tMVD : register(t5);
#endif
 Texture2D<float> tDepth : register(t2); Texture2D<float4> tCol : register(t3); Texture2D<float> tExp : register(t6); Texture2D<float4> tHeads : register(t9); Texture2D<float> tExp2 : register(t17);
RWTexture2D<float4> uHist : register(u1); RWTexture2D<float4> uOut : register(u2); RWTexture2D<float> uExp : register(u9); SamplerState smp : register(s0);
#if defined(UMK)
Texture2D<float> tMask : register(t10);      // (2026-12-03) the uncovered mask (UM.hlsl), half the output size per axis
#endif
cbuffer CB : register(b1) { float4 c0, c1, c2, c3; uint4 c4; float4 c5; float4 c6, c7, c8; };      // FSR 4's frame constants; c4 = out w, out h, reset, render w; c5 = asuint(render h), pre exposure, previous pre exposure, 0; c8 = own (inverted depth)
static const float G = -3.2654933929443359375;
#ifdef RMASK
#define RON(b) (((uint)c7.w & (b)) != 0u)      // (2026-12-03) skipped-frame rules on / off at run time: c7.w = 1 ghost fix, 2 particle rule, 4 firefly cap (the DLL's Full / Light sets)
#else
#define RON(b) true
#endif
static float kk; static float2 KU;
// (12-04, non-linear color, ctx flag 0x100): -D NL = AMD's non-linear form: color used as is (no log, no exposure, no inverse at the output)
#if defined(NL)
#define NLX k = 1.0; pe = 1.0;
float3 tm(float3 c) { return c; }
float3 itm(float3 v) { return v; }
#else
#define NLX
float3 tm(float3 c) { return max(log2(c * kk + 1.0) * 0.08137547969818115234375, 0.0); }
float3 itm(float3 v) { return max((exp2(max(v, 0.0) * 12.28870391845703125) - 1.0) * 0.006666666828095912933349609375, 0.0); }
#endif

#ifdef PT
#define TAP(p) tCol.Load(p).rgb
#else
#define TAP(p) tm(tCol.Load(p).rgb)
#endif
#if defined(G2)
#define NR 2
#else
#define NR 1
#endif
#if defined(U2)
#define NU 9
#else
#define NU 5
#endif
#ifndef NX
#define NX 8
#define NY 8
#endif
#ifdef THINL
// (2026-12-22, thin wires) thin-line exception to the motion clamp: history brighter than the new frame's 3x3 range is kept when it forms a thin line in the history
// (both neighbors along one of 4 directions also bright, both neighbors TLD pixels across it not), so a sub-pixel wire the new samples miss keeps its built-up
// brightness while panning. An isolated speck has no bright neighbors along any direction; a wide bright area or edge has a bright side across. Luma, log units.
#ifndef TLD
#define TLD 2
#endif
#ifndef TLCAP
#define TLCAP 100.0
#endif
float tlY(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
bool thinLine(float2 hp, float2 OUTS, float thr) {
  int2 c = int2(round(hp)), mxo = int2(OUTS) - 1; bool r = false;
  [unroll] for (int k = 0; k < 4; k++) { int2 a = k == 0 ? int2(1, 0) : k == 1 ? int2(0, 1) : k == 2 ? int2(1, 1) : int2(1, -1); int2 p = int2(-a.y, a.x);
    float a0 = tlY(tHist.Load(int3(clamp(c + a, 0, mxo), 0)).rgb), a1 = tlY(tHist.Load(int3(clamp(c - a, 0, mxo), 0)).rgb);
    float p0 = tlY(tHist.Load(int3(clamp(c + TLD * p, 0, mxo), 0)).rgb), p1 = tlY(tHist.Load(int3(clamp(c - TLD * p, 0, mxo), 0)).rgb);
#ifdef TLLONG
    float a2 = tlY(tHist.Load(int3(clamp(c + 2 * a, 0, mxo), 0)).rgb), a3 = tlY(tHist.Load(int3(clamp(c - 2 * a, 0, mxo), 0)).rgb); a0 = min(a0, a2); a1 = min(a1, a3);      // a longer line: 5 pixels
#endif
    r = r || (min(a0, a1) > thr && max(p0, p1) < thr); }
  return r; }
#endif

#ifdef WS
[WaveSize(WS)]
#endif
[numthreads(NX, NY, 1)] void main(uint3 id : SV_DispatchThreadID) {
  float2 OUTS = float2(c4.xy); int2 RDi = int2(c4.w, asint(c5.x)); if (id.x >= c4.x || id.y >= c4.y) return; int2 P = int2(id.xy);
  bool ae = c8.y != 0.0; float ex = ae ? tExp2.Load(int3(0, 0, 0)) : tExp.Load(int3(0, 0, 0)); if (!ae) ex = ex == 0.0 ? 1.0 : ex; float k = ex / c5.y, pe = tExp2.Load(int3(1, 0, 0)) / c5.z; kk = k * 150.0; NLX KU = c8.zw; if (all(P == 0) && !ae) uExp[uint2(1, 0)] = ex;
  float2 REN = float2(RDi), S = REN / OUTS, X = float2(P), bs = S * 0.5 - 0.5, j = bs + S * X + c1.zw;
  int2 rm = int2(round(bs + S * (X - 1.0))), r0 = int2(round(bs + S * X)), rp = int2(round(bs + S * (X + 1.0))), bp = r0; float best = tDepth.Load(int3(r0, 0)); int2 lo = min(rm, r0), hi = max(rp, r0); bool inv = c8.x != 0.0;
#if defined(FAST) || defined(D5)
  [unroll] for (int a = 0; a < 2; a++) [unroll] for (int b = 0; b < 2; b++) { int2 t = int2(a == 0 ? lo.x : hi.x, b == 0 ? lo.y : hi.y); float dd = tDepth.Load(int3(t, 0)); if (inv ? dd > best : dd < best) { best = dd; bp = t; } }
#else
  { int3 xs = int3(rm.x, r0.x, rp.x), ys = int3(rm.y, r0.y, rp.y); [unroll] for (int a = 0; a < 3; a++) [unroll] for (int b = 0; b < 3; b++) { if (a == 1 && b == 1) continue; int2 t = int2(xs[a], ys[b]); float dd = tDepth.Load(int3(t, 0)); if (inv ? dd > best : dd < best) { best = dd; bp = t; } } }
#endif
#if defined(DMVF_A)
  float2 mv = tMVD.Load(int3(P, 0)).xy * c2.xy * (REN / OUTS); bool ok = !(any(isnan(mv)) || any(isinf(mv)) || any(mv > 1e6)); if (!ok) mv = 0.0;      // (12-04) display-res motion read at this output pixel
#elif defined(DMVF_B)
  float2 mv = tMVD.Load(int3(clamp(int2((float2(bp) + 0.5) / S), int2(0, 0), int2(OUTS) - 1), 0)).xy * c2.xy * (REN / OUTS); bool ok = !(any(isnan(mv)) || any(isinf(mv)) || any(mv > 1e6)); if (!ok) mv = 0.0;      // (12-04) display-res motion at the output pixel of the nearest-depth render pixel
#else
  float2 mv = tMV.Load(int3(bp, 0)).xy * c2.xy; bool ok = !(any(isnan(mv)) || any(isinf(mv)) || any(mv > 1e6)); if (!ok) mv = 0.0;
#endif
  float2 hp = select(abs(mv) <= 0.03125 / OUTS, float2(0.0, 0.0), mv) * OUTS + X; bool inside = ok && all(hp >= 0.0) && all(hp <= OUTS - 1.0);
  float4 q = inside ? tHeads.SampleLevel(smp, (hp + 0.5) / OUTS, 0.0) : float4(0.0, 0.0, 0.0, -30.0);      // skipped frame: the last full frame's heads moved along this frame's motion; nothing there = trust 0
  float e1 = exp2(q.x), e2 = exp2(-q.x), A = 2.0 / (exp2(-q.y) + 1.0), B = 2.0 / (exp2(-q.z) + 1.0), al = 1.0 / (exp2(-q.w) + 1.0), rho = ((e1 - e2) / (e2 + e1)) * 2.0 * A * B, A2 = A * A, B2 = B * B;
  int2 r = int2(round(j)), f0 = int2(floor(j)), mx = RDi - 1; float3 cs = 0.0, fs = 0.0, lo_ = 1e9, hi_ = -1e9, s9 = 0.0;
#ifdef SMP
  float3 cc[9];
#endif
 float cw = 0.0, fw = 0.0, wm = 0.0; float2 IS = OUTS / REN;
#ifdef QW
  // (2026-12-05) QW: the 9 tap weights from per-row / per-column terms (computed once), the 2x2 weights separable (exp2(a) * exp2(b)); same kernel, last-bit rounding differs
  float2 g0q = float2(r) - j; float3 gXq = g0q.x + float3(-1.0, 0.0, 1.0), gYq = g0q.y + float3(-1.0, 0.0, 1.0), dXq = gXq * KU.x, dYq = gYq * KU.y;
  float3 qXq = dXq * dXq * (A2 * G), qYq = dYq * dYq * (B2 * G), rXq = dXq * (rho * G);
  float3 mXq = float3(r.x - 1 >= 0 ? 1.0 : 0.0, r.x >= 0 ? 1.0 : 0.0, r.x + 1 >= 0 ? 1.0 : 0.0), mYq = float3(r.y - 1 >= 0 ? 1.0 : 0.0, r.y >= 0 ? 1.0 : 0.0, r.y + 1 >= 0 ? 1.0 : 0.0);
  float3 vXq, vYq; [unroll] for (int iq = 0; iq < 3; iq++) { int txq = r.x + iq - 1, tyq = r.y + iq - 1; float axq = gXq[iq] * IS.x, ayq = gYq[iq] * IS.y;
    vXq[iq] = (txq >= f0.x && txq <= f0.x + 1) ? exp2(axq * axq * G) : 0.0; vYq[iq] = (tyq >= f0.y && tyq <= f0.y + 1) ? exp2(ayq * ayq * G) : 0.0; }
#endif
  [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
    int2 t = r + int2(x, y); float2 g = float2(t) - j; float3 c = TAP(int3(clamp(t, 0, mx), 0)); 
#ifdef QW
    float w = mXq[x + 1] * mYq[y + 1] * exp2(qXq[x + 1] + qYq[y + 1] + rXq[x + 1] * dYq[y + 1]);
#else
    float2 d = g * KU; float w = (t.x < 0 || t.y < 0) ? 0.0 : exp2(((d.y * rho + d.x * A2) * d.x + d.y * d.y * B2) * G);
#endif
   
    fs += w * c; fw += w; lo_ = min(lo_, c); hi_ = max(hi_, c); s9 += c;
#ifdef SMP
    cc[(y + 1) * 3 + (x + 1)] = c;
#endif
 
#ifdef QW
    float v = vXq[x + 1] * vYq[y + 1];
#else
    bool in2 = t.x >= f0.x && t.x <= f0.x + 1 && t.y >= f0.y && t.y <= f0.y + 1; float2 gg = g * IS; float v = in2 ? exp2((gg.x * gg.x + gg.y * gg.y) * G) : 0.0;
#endif
    cs += v * c; cw += v; wm = max(wm, v); }
  float3 cur = cs / cw, filt = fs / fw; wm *= 0.100000001490116119384765625;
  bool reset = c4.z != 0; float3 pre = reset ? cur : 0.0;
  if (ok && !reset) {
    float3 hc = 0.0;
#if defined(UMK)
    { bool cov = tMask.Load(int3(P / 2, 0)) > 0.5; if (cov && c6.x > 0.0 && RON(1u)) al = 0.0; }      // (2026-12-03) the ghost fix from the 2x2-block mask
#elif (defined(U1) || defined(U2)) && defined(GB)
    // (2026-12-03) the same ghost fix without the branch chain: all five motions read together, all five deeper tests' reads issued together (clamped inside the frame),
    // the results selected by the same conditions. Same arithmetic and comparisons as the per-pixel form below -> the same picture; two rounds of waiting instead of a chain.
    { int2 mxr = RDi - 1; bool cov = false; float dX = tDepth.Load(int3(bp, 0)); float2 m2v[5]; int2 qv[5];
      [unroll] for (int c = 0; c < 5; c++) { float R = 8.0; int e = (c - 1) & 3; float2 o = c == 0 ? float2(0.0, 0.0) : e == 0 ? float2(R, 0.0) : e == 1 ? float2(-R, 0.0) : e == 2 ? float2(0.0, R) : float2(0.0, -R);
        float2 src = (c == 0 ? hp : X + o); m2v[c] = tMV.Load(int3(clamp(int2(round(bs + S * src)), 0, mxr), 0)).xy * c2.xy; }
      [unroll] for (int c = 0; c < 5; c++) { float2 qq2 = hp - m2v[c] * OUTS; qv[c] = int2(round(bs + S * qq2)); }
      [unroll] for (int c = 0; c < 5; c++) { int2 qc = clamp(qv[c], 0, mxr); float2 m3 = tMV.Load(int3(qc, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qc, 0));
        bool dif = any(abs((m2v[c] - mv) * OUTS) > 0.5), inb = all(qv[c] >= 0) && all(qv[c] <= mxr); bool nr = inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02;
        cov = cov || (dif && inb && nr && all(abs((m3 - m2v[c]) * OUTS) <= 0.5)); }
      if (cov && c6.x > 0.0 && RON(1u)) al = 0.0; }
#elif (defined(U1) || defined(U2)) && defined(GQ)
    // (2026-12-03) cheaper ghost fix: the four outer lookups (8 px away) are almost the same for a 2x2 pixel block, so each pixel of the block does ONE of them and the block shares
    // the results through wave lane reads (lanes l, l^1, l^8, l^9 = a 2x2 block of the 8x8 group); every pixel still does its own center test (its own moved position).
    // Waves under 16 lanes: the per-pixel form. Picture: the outer tests use a neighbor's position (1 px off) and motion.
    { int2 mxr = RDi - 1; bool cov = false, cvo = false; float dX = tDepth.Load(int3(bp, 0));
      uint li = WaveGetLaneIndex(); bool wq = WaveGetLaneCount() >= 16;
      [unroll] for (int c = 0; c < 5; c++) {
        if (c > 0 && wq && (int)(((li & 1u) | ((li >> 2u) & 2u)) + 1u) != c) continue;
        float R = 8.0; int e = (c - 1) & 3; float2 o = c == 0 ? float2(0.0, 0.0) : e == 0 ? float2(R, 0.0) : e == 1 ? float2(-R, 0.0) : e == 2 ? float2(0.0, R) : float2(0.0, -R);
        float2 src = (c == 0 ? hp : X + o); float2 m2 = tMV.Load(int3(clamp(int2(round(bs + S * src)), 0, mxr), 0)).xy * c2.xy; bool hit = false; if (any(abs((m2 - mv) * OUTS) > 0.5)) {
          float2 qq2 = hp - m2 * OUTS; int2 qt = int2(round(bs + S * qq2));
          if (all(qt >= 0) && all(qt <= mxr)) { float2 m3 = tMV.Load(int3(qt, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qt, 0)); bool nr = inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02; hit = nr && all(abs((m3 - m2) * OUTS) <= 0.5); } }
        if (c == 0) cov = hit; else cvo = cvo || hit; }
      if (wq) { uint b = cvo ? 1u : 0u; b |= WaveReadLaneAt(b, li ^ 1u) | WaveReadLaneAt(b, li ^ 8u) | WaveReadLaneAt(b, li ^ 9u); cvo = b != 0u; }
      cov = cov || cvo;
      if (cov && c6.x > 0.0 && RON(1u)) al = 0.0; }
#elif defined(U1) || defined(U2)
    { int2 mxr = RDi - 1; bool cov = false; float dX = tDepth.Load(int3(bp, 0));
      [unroll] for (int c = 0; c < NU; c++) { float R = c < 5 ? 8.0 : 24.0; int e = (c - 1) & 3; float2 o = c == 0 ? float2(0.0, 0.0) : e == 0 ? float2(R, 0.0) : e == 1 ? float2(-R, 0.0) : e == 2 ? float2(0.0, R) : float2(0.0, -R);
        float2 src = (c == 0 ? hp : X + o); float2 m2 = tMV.Load(int3(clamp(int2(round(bs + S * src)), 0, mxr), 0)).xy * c2.xy; if (any(abs((m2 - mv) * OUTS) > 0.5)) {
          float2 qq2 = hp - m2 * OUTS; int2 qt = int2(round(bs + S * qq2));
          if (all(qt >= 0) && all(qt <= mxr)) { float2 m3 = tMV.Load(int3(qt, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qt, 0)); bool nr = inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02; cov = cov || (nr && all(abs((m3 - m2) * OUTS) <= 0.5)); } } }
      if (cov && c6.x > 0.0 && RON(1u)) al = 0.0; }
#endif
#if defined(EDGEH)
    { float2 hpS = clamp(hp, 0.0, OUTS - 1.0);      // (12-04, dark edge line) history just off-screen: the nearest edge history, as the AMD prepass clamps (was black)
      float2 u = hpS + 0.5, fl = floor(u - 0.5), cp = fl + 0.5, qq = u - cp, hh = qq * 0.5, q2 = qq * qq, q15 = qq * 1.5, w0 = ((1.0 - hh) * qq - 0.5) * qq, w2 = ((2.0 - q15) * qq + 0.5) * qq, w3 = (hh - 0.5) * q2, w12 = ((q15 - 2.5) * q2 + 1.0) + w2;
#else
    if (inside) {
      float2 u = hp + 0.5, fl = floor(u - 0.5), cp = fl + 0.5, qq = u - cp, hh = qq * 0.5, q2 = qq * qq, q15 = qq * 1.5, w0 = ((1.0 - hh) * qq - 0.5) * qq, w2 = ((2.0 - q15) * qq + 0.5) * qq, w3 = (hh - 0.5) * q2, w12 = ((q15 - 2.5) * q2 + 1.0) + w2;
#endif
      float2 u0 = (fl - 0.5) / OUTS, u1 = (w2 / w12 + cp) / OUTS, u3 = (fl + 2.5) / OUTS;
#define T(x_, y_) tHist.SampleLevel(smp, float2(x_, y_), 0.0).rgb
      #if defined(CURVE)
      { int2 f = int2(fl), mxo = int2(OUTS) - 1; float4 wx = float4(w0.x, w12.x - w2.x, w2.x, w3.x), wy = float4(w0.y, w12.y - w2.y, w2.y, w3.y);      // curved 10-bit history: texels read exactly, decoded (x * x), then filtered
        [unroll] for (int yy = 0; yy < 4; yy++) { float3 rw = 0.0; [unroll] for (int xx = 0; xx < 4; xx++) { float3 e = tHist.Load(int3(clamp(f + int2(xx - 1, yy - 1), 0, mxo), 0)).rgb; rw += wx[xx] * (e * e); } hc += wy[yy] * rw; } }
      #elif defined(H5)
      { float wc = w12.x * w12.y, wl = w0.x * w12.y, wr = w3.x * w12.y, wt = w12.x * w0.y, wb = w12.x * w3.y, ws = wc + wl + wr + wt + wb; hc = (T(u1.x, u1.y) * wc + T(u0.x, u1.y) * wl + T(u3.x, u1.y) * wr + T(u1.x, u0.y) * wt + T(u1.x, u3.y) * wb) / ws; }
      #elif defined(H1)
      hc = T(u.x / OUTS.x, u.y / OUTS.y);
      #else
      hc = (T(u1.x, u1.y) * w12.x + T(u0.x, u1.y) * w0.x + T(u3.x, u1.y) * w3.x) * w12.y + (T(u1.x, u0.y) * w12.x + T(u0.x, u0.y) * w0.x + T(u3.x, u0.y) * w3.x) * w0.y + (T(u1.x, u3.y) * w12.x + T(u0.x, u3.y) * w0.x + T(u3.x, u3.y) * w3.x) * w3.y;
      #endif
    }
    pre = tm(itm(hc) / pe) * (1.0 - wm) + wm * cur;
#if defined(G1) || defined(G2)
    { bool df = false; int2 mxr = RDi - 1;
      [unroll] for (int rr = 0; rr < NR; rr++) { float R = rr == 0 ? 8.0 : 24.0;
        [unroll] for (int d = 0; d < 4; d++) { float2 o = d == 0 ? float2(R, 0.0) : d == 1 ? float2(-R, 0.0) : d == 2 ? float2(0.0, R) : float2(0.0, -R);
          float2 m2 = tMV.Load(int3(clamp(int2(round(bs + S * (X + o))), 0, mxr), 0)).xy * c2.xy; df = df || any(abs((m2 - mv) * OUTS) > 0.5);
#if defined(G1H)
          // (12-03, plate effect 1) the same test around the history SOURCE hp: an edge that moved differently next to where this pixel's history comes from
#if defined(G1HG)
          [branch] if (any(abs(hp - X) > 4.0))      // (12-03) gated: only when the history comes from more than 4 px away (closer, the test around X already covers it)
#endif
          { float2 m4 = tMV.Load(int3(clamp(int2(round(bs + S * (hp + o))), 0, mxr), 0)).xy * c2.xy; df = df || any(abs((m4 - mv) * OUTS) > 0.5); }
#if defined(G1H2)
          { float2 o2 = o * 0.25; float2 m5 = tMV.Load(int3(clamp(int2(round(bs + S * (hp + o2))), 0, mxr), 0)).xy * c2.xy; df = df || any(abs((m5 - mv) * OUTS) > 0.5); }
#endif
#endif
        }
#if defined(G1HM)
        // (12-03, plate effect 1, lighter form) only 2 reads around the history source, along the motion direction (where the edge copy forms), no branch
        { float2 dv = mv * OUTS; float2 dn = dv * (R * rsqrt(max(dot(dv, dv), 1e-6)));
          float2 m4 = tMV.Load(int3(clamp(int2(round(bs + S * (hp + dn))), 0, mxr), 0)).xy * c2.xy; df = df || any(abs((m4 - mv) * OUTS) > 0.5);
          float2 m5 = tMV.Load(int3(clamp(int2(round(bs + S * (hp - dn))), 0, mxr), 0)).xy * c2.xy; df = df || any(abs((m5 - mv) * OUTS) > 0.5); }
#endif
        }
      if (df && c6.x > 0.0 && RON(1)) {
#if defined(G1D)
        pre = min(pre, hi_);      // (12-03) guarded: only pulls stale bright history down; lifting dark history (white specks in Wukong at 4K) is left to the 0.08 clamp
#elif defined(G1S)
        pre = min(max(pre, lo_ - 0.5 * c6.x), hi_);      // (12-03) guarded: down to the new samples' range, up only to half the usual slack
#else
        pre = min(max(pre, lo_), hi_);
#endif
      } }      // (12-03) part of the ghost fix set (rule mask bit 1)
#endif
#ifdef THINL
    if (c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) { bool tl = any(pre > hi_ + c6.x) && thinLine(hp, OUTS, tlY(hi_) + c6.x); pre = tl ? min(max(pre, lo_ - c6.x), hi_ + TLCAP) : min(max(pre, lo_ - c6.x), hi_ + c6.x); }
#else
    if (c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) pre = min(max(pre, lo_ - c6.x), hi_ + c6.x);
#endif      // ghosts next to moving objects: history held to the new frame's 3x3 colors
  }
#if defined(SMP) && defined(CAPSHARE)
  float hL9[9];      // (2026-12-03) the 3x3 history luma, read once for the particle test and the firefly cap's line guard
#endif
#ifdef SMP
  // Old lossy changed-content test (SB_SAMPLE 2, SAMPLEABS 0.05, SAMPLEFULL 1, SAMPLEALL; with SB_BLOB, or SB_LONE when SMPLONE is set), ported 2026-12-03: the nearest new sample
  // (center of the nine) outside the 3x3 history range around the moved position by more than 2 x range + 0.05 is changed content without motion vectors (particles, sparks):
  // the skipped frame takes the new frame by how far (all of it 1 x range beyond the threshold). Brighter side: counted only as far as a neighbor bears it out (BLOB: one in both
  // directions; LONE: the second largest of the nine), so single sparkles (glints, traced-reflection noise) do not pass. No motion gate (such content has no motion vectors).
  if (ok && !reset && c6.x > 0.0 && inside && RON(2u)) {
    int2 hq = clamp(int2(round(hp)), 0, int2(OUTS) - 1), mxo = int2(OUTS) - 1; float3 hmin = 1e9, hmax = -1e9;
    [unroll] for (int yy = -1; yy <= 1; yy++) [unroll] for (int xx = -1; xx <= 1; xx++) { float3 hv = tHist.Load(int3(clamp(hq + int2(xx, yy), 0, mxo), 0)).rgb; hmin = min(hmin, hv); hmax = max(hmax, hv);
#if defined(SMP) && defined(CAPSHARE)
      hL9[(yy + 1) * 3 + xx + 1] = dot(hv, float3(0.2126, 0.7152, 0.0722));
#endif
    }
    float3 s0 = cc[4], up;
#ifdef SMPLONE
    { float3 m1 = -1e9, m2 = -1e9; [unroll] for (int i = 0; i < 9; i++) { float3 v = cc[i]; m2 = max(m2, min(m1, v)); m1 = max(m1, v); } up = min(s0, m2); }
#else
    up = min(s0, min(max(cc[3], cc[5]), max(cc[1], cc[7])));
#endif
#if defined(SMPUP)
    float3 dn = hmax;      // bright side only (2026-12-03, sp3): dark aliased samples in foliage are not taken for changed content
#elif defined(SMPDN2)
    float3 dn = max(s0, max(min(cc[3], cc[5]), min(cc[1], cc[7])));      // dark side with the same neighbor support (sp4): a dark sample counts only as far as a neighbor in both directions bears it out
#else
    float3 dn = s0;
#endif
#ifdef SMPT3
    float3 rg = hmax - hmin, th = 3.0 * rg + 0.1, ov = max(max(up - hmax, hmin - dn) - th, 0.0), f = saturate(ov / max(rg, 1e-4));      // sp6: stricter threshold
#else
    float3 rg = hmax - hmin, th = 2.0 * rg + 0.05, ov = max(max(up - hmax, hmin - dn) - th, 0.0), f = saturate(ov / max(rg, 1e-4));
#endif
#ifdef SMPHALF
    f *= 0.5;      // sp5: take at most half of the new frame
#endif
    al *= 1.0 - max(f.x, max(f.y, f.z));
  }
#endif
  float3 hn = pre * al + (1.0 - al) * filt;
#ifdef CAP
  // Old Lite lossy cap (SB_CAP 0, CAPABS 0.05) + line guard (SB_LINEGUARD 0.1, LINEGUARDREL 0.5), ported 2026-12-03 for fireflies: a skipped frame may not be brighter than the
  // brightest of the nine new samples + 0.05 (a firefly that moved without motion vectors leaves a stale bright dot in the history); not on a thin line of the history
  // (both opposite neighbors on one of 4 axes at least half as bright as the pixel), where the cap made wires at rest flicker. No motion gate; gated on c6.x (skipped frames, every size).
  if (ok && !reset && c6.x > 0.0 && inside && RON(4u)) {
    int2 hq = clamp(int2(round(hp)), 0, int2(OUTS) - 1), mxo = int2(OUTS) - 1; float L[9];
#if defined(SMP) && defined(CAPSHARE)
    if (RON(2u)) { [unroll] for (int i9 = 0; i9 < 9; i9++) L[i9] = hL9[i9]; }      // the particle test's reads (same block, same positions)
    else
#endif
    { [unroll] for (int yy = -1; yy <= 1; yy++) [unroll] for (int xx = -1; xx <= 1; xx++) L[(yy + 1) * 3 + xx + 1] = dot(tHist.Load(int3(clamp(hq + int2(xx, yy), 0, mxo), 0)).rgb, float3(0.2126, 0.7152, 0.0722)); }
#if defined(CAPGUARD2)
    // (2026-12-03) real lines only: both opposite neighbors bright on one axis AND both across it darker (a stale firefly is a soft blob, bright on every axis: still capped)
    float g = 0.5 * L[4]; bool hz = L[3] >= g && L[5] >= g, vt = L[1] >= g && L[7] >= g, d1 = L[0] >= g && L[8] >= g, d2 = L[2] >= g && L[6] >= g;
    bool onl = (hz && L[1] < g && L[7] < g) || (vt && L[3] < g && L[5] < g) || (d1 && L[2] < g && L[6] < g) || (d2 && L[0] < g && L[8] < g);
#elif defined(CAPGUARD)
    float g = 0.5 * L[4]; bool onl = (L[3] >= g && L[5] >= g) || (L[1] >= g && L[7] >= g) || (L[0] >= g && L[8] >= g) || (L[2] >= g && L[6] >= g);
#else
    bool onl = false;
#endif
#if defined(CAPCONF)
    if (!onl && round(tHist.Load(int3(hq, 0)).a * 3.0) < CAPCONF) hn = min(hn, hi_ + 0.05);      // only where the new frames have stopped confirming the bright history
#elif defined(CAPAGE)
    if (!onl && round(tHist.Load(int3(hq, 0)).a * 3.0) < CAPAGE) hn = min(hn, hi_ + 0.05);      // (2026-12-03) only where the history is young (a firefly that moved); steady detail (wires) keeps its history
#else
    if (!onl) hn = min(hn, hi_ + 0.05);
#endif
  }
#endif
#if defined(KEEP) || defined(WCAP) || defined(DSK)
  // Old lossy skipped-frame rules, ported 2026-12-03 (same log tone-mapped units as AMD's postpass, so the old thresholds carry over; inventory: upgrid/rules/INVENTORY.md).
  // Gated like the other protections on c6.x (set on skipped frames at every size, Ultra Performance included) and on motion (the old rules never acted where the rest rule held).
  if (ok && !reset && c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) {
    float3 m9 = s9 * (1.0 / 9.0), h0 = pre; bool dedge = false;
    { float d0 = tDepth.Load(int3(r0, 0)); int2 mxd = RDi - 1;      // depth edge at this pixel's render sample: |depth here - depth r away| > 0.02 x the larger (radii 1, 2, 3; 4 directions)
      [unroll] for (int rr = 1; rr <= 3; rr++) [unroll] for (int dd = 0; dd < 4; dd++) { int2 o = dd == 0 ? int2(rr, 0) : dd == 1 ? int2(-rr, 0) : dd == 2 ? int2(0, rr) : int2(0, -rr);
        float d1 = tDepth.Load(int3(clamp(r0 + o, 0, mxd), 0)); dedge = dedge || abs(d0 - d1) > 0.02 * max(abs(d0), abs(d1)); } }
#ifdef KEEP
    { bool3 kb = and(m9 >= 0.7 * h0, dedge.xxx); hn = select(kb, max(hn, 0.9 * h0), hn); }      // fleck keep (SB_HKEEP 0.1, HKISO 0.7 mean, HKDEPTH 0.02 r1-3): a dark fleck may not pull a pixel more than 10% under its history
#endif
#ifdef DSK
    { bool3 db = and(hi_ >= h0, (!dedge).xxx); hn = select(db, max(hn, 0.8 * h0), hn); }      // dark-speck rule dsfl20 (SB_HKTEX 1.0, HKTEXR 0.2, HKTEXFLAT): thin bright detail on flat surfaces, floor 20% under the history
#endif
#ifdef WCAP
    { bool3 ub = and(m9 <= 1.7 * h0, dedge.xxx); hn = select(ub, min(hn, 1.5 * h0), hn); }      // white-speck cap (SB_HUP 0.5, HUPISO 1.7, HUPDEPTH): a lone bright sample may not lift a pixel more than 50% over its history
#endif
  }
#endif
#if defined(CONF)
  // (2026-12-03, fireflies, second form) "confirmed" counter in the history's 4th channel, 0..3 (/3): set to 3 when the brightest of the nine new samples is at least about as
  // bright as the history (luma >= history - 0.05), else one lower. A sub-pixel wire the samples miss on some frames stays up; a blinking firefly that went out drains in 3 frames.
  float ha = 1.0;
  if (ok && !reset && inside) { float ap = round(tHist.Load(int3(clamp(int2(round(hp)), 0, int2(OUTS) - 1), 0)).a * 3.0); float3 W3 = float3(0.2126, 0.7152, 0.0722);
    ha = dot(hi_, W3) >= dot(pre, W3) - 0.05 ? 1.0 : max(ap - 1.0, 0.0) / 3.0; }
#elif defined(AGE)
  // (2026-12-03, fireflies) history age in the spare 4th channel: frames this pixel's history stayed steady (|new - history| < 0.03 in the log units), 0..3, stored /3
  // (exact in the 2 bits FastHistory's 10-bit history keeps there); 0 where the history position is new, off screen or reset. Read by the skipped frame's firefly cap.
  float ha = 0.0;
  if (ok && !reset && inside) { float ap = round(tHist.Load(int3(clamp(int2(round(hp)), 0, int2(OUTS) - 1), 0)).a * 3.0); ha = all(abs(hn - pre) < 0.03) ? min(ap + 1.0, 3.0) / 3.0 : 0.0; }
#else
  float ha = hn.x;
#endif
#if defined(HSCB)
  uHist[P] = float4(hn * (1.0 - c5.w), ha);      // FastHistory: c5.w = 0.00034 with Lite's 10-bit history (the 16-bit store's average rounding toward zero), else 0 (x 1.0 exactly)
#elif defined(EPS) && defined(CURVE)
  uHist[P] = float4(sqrt(max(hn * (1.0 - EPS), 0.0)), 0.0);      // stored as sqrt (10-bit UNORM)
#elif defined(EPS)
  uHist[P] = float4(hn * (1.0 - EPS), ha);      // 10-bit history: the 16-bit store's average rounding toward zero, kept (see F_h.hlsl)
#else
  uHist[P] = float4(hn, ha);
#endif
  uOut[P] = float4(clamp(itm(hn) / k, 0.0, 64000.0), 1.0);
}
