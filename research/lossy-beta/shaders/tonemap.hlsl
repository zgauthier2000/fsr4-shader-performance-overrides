// 4K final pass: history blend + filter from the heads (NS)
Texture2D<float4> tHist : register(t0); Texture2D<float2> tMV : register(t1); Texture2D<float> tDepth : register(t2); Texture2D<float4> tCol : register(t3); Texture2D<float> tExp : register(t6); Texture2D<float4> tHeads : register(t9); Texture2D<float> tExp2 : register(t17);
RWTexture2D<float4> uT : register(u0);  SamplerState smp : register(s0);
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

[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
  int2 RDi = int2(c4.w, asint(c5.x)); if (int(id.x) >= RDi.x || int(id.y) >= RDi.y) return;
  bool ae = c8.y != 0.0; float ex = ae ? tExp2.Load(int3(0, 0, 0)) : tExp.Load(int3(0, 0, 0)); if (!ae) ex = ex == 0.0 ? 1.0 : ex; kk = ex / c5.y * 150.0; uT[id.xy] = float4(tm(tCol.Load(int3(id.xy, 0)).rgb), 1.0); }
