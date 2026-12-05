// SPDX-License-Identifier: GPL-2.0-or-later
// BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
// 4K final pass: history blend + filter from the heads (NS)
Texture2D<float4> tHist : register(t0); Texture2D<float2> tMV : register(t1);
#if defined(DMVF_A) || defined(DMVF_B)
Texture2D<float2> tMVD : register(t5);
#endif
 Texture2D<float> tDepth : register(t2); Texture2D<float4> tCol : register(t3); Texture2D<float> tExp : register(t6); Texture2D<float4> tHeads : register(t9); Texture2D<float> tExp2 : register(t17);
RWTexture2D<float4> uHist : register(u1); RWTexture2D<float4> uOut : register(u2); RWTexture2D<float> uExp : register(u9); SamplerState smp : register(s0);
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

#ifndef NX
#define NX 8
#define NY 8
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
  [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
    int2 t = r + int2(x, y); float2 g = float2(t) - j; float3 c = tm(tCol.Load(int3(clamp(t, 0, mx), 0)).rgb); float2 d = g * KU; float w = (t.x < 0 || t.y < 0) ? 0.0 : exp2(((d.y * rho + d.x * A2) * d.x + d.y * d.y * B2) * G);
    fs += w * c; fw += w; lo_ = min(lo_, c); hi_ = max(hi_, c); bool in2 = t.x >= f0.x && t.x <= f0.x + 1 && t.y >= f0.y && t.y <= f0.y + 1; float2 gg = g * IS; float v = in2 ? exp2((gg.x * gg.x + gg.y * gg.y) * G) : 0.0; cs += v * c; cw += v; wm = max(wm, v); }
  float3 cur = cs / cw, filt = fs / fw; wm *= 0.100000001490116119384765625;
  int2 rm = int2(round(bs + S * (X - 1.0))), r0 = int2(round(bs + S * X)), rp = int2(round(bs + S * (X + 1.0))), bp = r0; float best = tDepth.Load(int3(r0, 0)); int2 lo = min(rm, r0), hi = max(rp, r0); bool inv = c8.x != 0.0;
#ifdef FAST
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
      hc = (T(u1.x, u1.y) * w12.x + T(u0.x, u1.y) * w0.x + T(u3.x, u1.y) * w3.x) * w12.y + (T(u1.x, u0.y) * w12.x + T(u0.x, u0.y) * w0.x + T(u3.x, u0.y) * w3.x) * w0.y + (T(u1.x, u3.y) * w12.x + T(u0.x, u3.y) * w0.x + T(u3.x, u3.y) * w3.x) * w3.y;
    }
    pre = tm(itm(hc) / pe) * (1.0 - wm) + wm * cur;
    if (c6.x > 0.0 && any(abs(mv * OUTS) > 0.25)) pre = min(max(pre, lo_ - c6.x), hi_ + c6.x);      // ghosts next to moving objects: history held to the new frame's 3x3 colors
  }
  float3 hn = pre * al + (1.0 - al) * filt;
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
#ifdef HSCB
  uHist[P] = float4(hn * (1.0 - c5.w), ha);      // FastHistory store scale (c5.w = 0 when off)
#else
  uHist[P] = float4(hn, ha);
#endif
  uOut[P] = float4(clamp(itm(hn) / k, 0.0, 64000.0), 1.0);
}
