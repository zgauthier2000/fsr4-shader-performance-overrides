// (2026-12-05) QW on by default: tap weights from per-row / per-column terms, 2x2 weights separable. -D NOQW = the earlier form.
#ifndef NOQW
#define QW
#endif
// SPDX-License-Identifier: GPL-2.0-or-later
// BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
// 4K final pass: history blend + filter from the heads (NS)
Texture2D<float4> tHist : register(t0); Texture2D<float2> tMV : register(t1);
#if defined(DMVF_A) || defined(DMVF_B)
Texture2D<float2> tMVD : register(t5);
#endif
 Texture2D<float> tDepth : register(t2); Texture2D<float4> tCol : register(t3); Texture2D<float> tExp : register(t6); Texture2D<float4> tHeads : register(t9); Texture2D<float> tExp2 : register(t17);
RWTexture2D<float4> uHist : register(u1);
#ifdef DIAG16
RWTexture2D<float4> uH16 : register(u10);
#endif
 RWTexture2D<float4> uOut : register(u2); RWTexture2D<float> uExp : register(u9); SamplerState smp : register(s0);
#if defined(UMF)
Texture2D<float> tMask : register(t10);      // (2026-12-03) the uncovered mask (UM.hlsl), half the output size per axis
#endif
cbuffer CB : register(b1) { float4 c0, c1, c2, c3; uint4 c4; float4 c5; float4 c6, c7, c8; };      // FSR 4's frame constants; c4 = out w, out h, reset, render w; c5 = asuint(render h), pre exposure, previous pre exposure, 0; c8 = own (inverted depth)
static const float G = -3.2654933929443359375;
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
  float4 q = tHeads.SampleLevel(smp, (X + 0.5) / OUTS, 0.0);
  float e1 = exp2(q.x), e2 = exp2(-q.x), A = 2.0 / (exp2(-q.y) + 1.0), B = 2.0 / (exp2(-q.z) + 1.0), al = 1.0 / (exp2(-q.w) + 1.0), rho = ((e1 - e2) / (e2 + e1)) * 2.0 * A * B, A2 = A * A, B2 = B * B;
  int2 r = int2(round(j)), f0 = int2(floor(j)), mx = RDi - 1; float3 cs = 0.0, fs = 0.0, lo_ = 1e9, hi_ = -1e9; float cw = 0.0, fw = 0.0, wm = 0.0; float2 IS = OUTS / REN;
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
   
    fs += w * c; fw += w; lo_ = min(lo_, c); hi_ = max(hi_, c); 
#ifdef QW
    float v = vXq[x + 1] * vYq[y + 1];
#else
    bool in2 = t.x >= f0.x && t.x <= f0.x + 1 && t.y >= f0.y && t.y <= f0.y + 1; float2 gg = g * IS; float v = in2 ? exp2((gg.x * gg.x + gg.y * gg.y) * G) : 0.0;
#endif
    cs += v * c; cw += v; wm = max(wm, v); }
  float3 cur = cs / cw, filt = fs / fw; wm *= 0.100000001490116119384765625;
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
  float2 hp = select(abs(mv) <= 0.03125 / OUTS, float2(0.0, 0.0), mv) * OUTS + X; bool inside = ok && all(hp >= 0.0) && all(hp <= OUTS - 1.0); bool reset = c4.z != 0; float3 pre = reset ? cur : 0.0;
  if (ok && !reset) {
    float3 hc = 0.0;
#if defined(EDGEH)
    { float2 hpS = clamp(hp, 0.0, OUTS - 1.0);      // (12-04, dark edge line) history just off-screen: the nearest edge history, as the AMD prepass clamps (was black)
      float2 u = hpS + 0.5, fl = floor(u - 0.5), cp = fl + 0.5, qq = u - cp, hh = qq * 0.5, q2 = qq * qq, q15 = qq * 1.5, w0 = ((1.0 - hh) * qq - 0.5) * qq, w2 = ((2.0 - q15) * qq + 0.5) * qq, w3 = (hh - 0.5) * q2, w12 = ((q15 - 2.5) * q2 + 1.0) + w2;
#else
    if (inside) {
      float2 u = hp + 0.5, fl = floor(u - 0.5), cp = fl + 0.5, qq = u - cp, hh = qq * 0.5, q2 = qq * qq, q15 = qq * 1.5, w0 = ((1.0 - hh) * qq - 0.5) * qq, w2 = ((2.0 - q15) * qq + 0.5) * qq, w3 = (hh - 0.5) * q2, w12 = ((q15 - 2.5) * q2 + 1.0) + w2;
#endif
      float2 u0 = (fl - 0.5) / OUTS, u1 = (w2 / w12 + cp) / OUTS, u3 = (fl + 2.5) / OUTS;
#define T(x_, y_) tHist.SampleLevel(smp, float2(x_, y_), 0.0).rgb
      #if defined(HLOAD)
      { int2 f = int2(fl), mxo = int2(OUTS) - 1; float4 wx = float4(w0.x, w12.x - w2.x, w2.x, w3.x), wy = float4(w0.y, w12.y - w2.y, w2.y, w3.y);      // 4 x 4 texels read exactly (no hardware filtering), same weights as the 9 filtered taps
        [unroll] for (int yy = 0; yy < 4; yy++) { float3 rw = 0.0; [unroll] for (int xx = 0; xx < 4; xx++) { float3 e = tHist.Load(int3(clamp(f + int2(xx - 1, yy - 1), 0, mxo), 0)).rgb;
#ifdef CURVE
          e = e * e;      // curved 10-bit history: decode
#endif
          rw += wx[xx] * e; } hc += wy[yy] * rw; }
#if defined(EPS) && !defined(EPSNU)
        hc /= (1.0 - EPS);      // undo the store scale (the prepass reads the scaled values: its half-precision samples of a 10-bit texture round to nearest, a 16-bit one's toward zero)
#endif
      }
      #elif defined(H5)
      { float wc = w12.x * w12.y, wl = w0.x * w12.y, wr = w3.x * w12.y, wt = w12.x * w0.y, wb = w12.x * w3.y, ws = wc + wl + wr + wt + wb; hc = (T(u1.x, u1.y) * wc + T(u0.x, u1.y) * wl + T(u3.x, u1.y) * wr + T(u1.x, u0.y) * wt + T(u1.x, u3.y) * wb) / ws; }
      #elif defined(H1)
      hc = T(u.x / OUTS.x, u.y / OUTS.y);
      #else
      hc = (T(u1.x, u1.y) * w12.x + T(u0.x, u1.y) * w0.x + T(u3.x, u1.y) * w3.x) * w12.y + (T(u1.x, u0.y) * w12.x + T(u0.x, u0.y) * w0.x + T(u3.x, u0.y) * w3.x) * w0.y + (T(u1.x, u3.y) * w12.x + T(u0.x, u3.y) * w0.x + T(u3.x, u3.y) * w3.x) * w3.y;
      #endif
    }
    pre = tm(itm(hc) / pe) * (1.0 - wm) + wm * cur;
#ifdef THINL
    if (c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) { bool tl = any(pre > hi_ + c6.x) && thinLine(hp, OUTS, tlY(hi_) + c6.x); pre = tl ? min(max(pre, lo_ - c6.x), hi_ + TLCAP) : min(max(pre, lo_ - c6.x), hi_ + c6.x); }
#else
    if (c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) pre = min(max(pre, lo_ - c6.x), hi_ + c6.x);
#endif      // ghosts next to moving objects: history held to the new frame's 3x3 colors
  }
#ifdef UMF
  if (ok && !reset && c6.x > 0.0 && tMask.Load(int3(P / 2, 0)) > 0.5) al *= 0.5;      // (2026-12-03, ghost outline B) half trust in just-uncovered history on full frames, from the 2x2-block mask
#endif
#ifdef U1F
  // (2026-12-03, ghost outline B) the skipped frame's uncovered test on FULL frames: a nearer surface that moved differently stood where this pixel's content was -> no trust in the
  // history here (the coarse network grid cannot see where a just-uncovered band starts). Same test as F_k_h.hlsl U1 (center + 4 lookups at 8 px); gated on c6.x (not at UP full frames).
  if (ok && !reset && c6.x > 0.0) { int2 mxr = RDi - 1; bool cov = false; float dX = tDepth.Load(int3(bp, 0));
    [unroll] for (int c = 0; c < 5; c++) { float R = 8.0; int e = (c - 1) & 3; float2 o = c == 0 ? float2(0.0, 0.0) : e == 0 ? float2(R, 0.0) : e == 1 ? float2(-R, 0.0) : e == 2 ? float2(0.0, R) : float2(0.0, -R);
      float2 src = (c == 0 ? hp : X + o); float2 m2 = tMV.Load(int3(clamp(int2(round(bs + S * src)), 0, mxr), 0)).xy * c2.xy; if (any(abs((m2 - mv) * OUTS) > 0.5)) {
        float2 qq2 = hp - m2 * OUTS; int2 qt = int2(round(bs + S * qq2));
        if (all(qt >= 0) && all(qt <= mxr)) { float2 m3 = tMV.Load(int3(qt, 0)).xy * c2.xy; float dq = tDepth.Load(int3(qt, 0)); bool nr = inv ? dq > dX * 1.02 : (1.0 - dq) > (1.0 - dX) * 1.02; cov = cov || (nr && all(abs((m3 - m2) * OUTS) <= 0.5)); } } }
#ifdef U1FH
    if (cov) al *= 0.5;      // softer form: half the trust
#else
    if (cov) al = 0.0;
#endif
  }
#endif
  float3 hn = pre * al + (1.0 - al) * filt;
#ifdef PROBE2
  { float3 rb = tHist.SampleLevel(smp, (float2(P) + float2(0.8, 1.1)) / OUTS, 0.0).rgb; float3 v = frac(float3(float(P.x) * 0.000731 + float(P.y) * 0.0137, float(P.x) * 0.00211 + float(P.y) * 0.00059, float(P.x ^ P.y) * 0.00097)); uHist[P] = float4(v, 0.5); uOut[P] = float4(rb, 1.0); return; }      // filter probe: bilinear read at +0.3 / +0.6 texel
#endif
#ifdef PROBE
  { float3 rb = tHist.Load(int3(P, 0)).rgb; float3 v = frac(float3(float(P.x) * 0.000731 + float(P.y) * 0.0137, float(P.x) * 0.00211 + float(P.y) * 0.00059, float(P.x ^ P.y) * 0.00097)); uHist[P] = float4(v, 0.5); uOut[P] = float4(rb, 1.0); return; }      // store probe: write a known pattern, output what the next frame reads back
#endif
#ifdef DIAG16
  uH16[P] = float4(hn, hn.x);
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
  uHist[P] = float4(hn * (1.0 - EPS), ha);
#else
  uHist[P] = float4(hn, ha);
#endif
  uOut[P] = float4(clamp(itm(hn) / k, 0.0, 64000.0), 1.0);
}
