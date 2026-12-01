// SPDX-License-Identifier: GPL-2.0-or-later
// BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
// Deep.hlsl (2026-12-01): 4.1.1 deep passes 7, 8, 9 (PASS) rewritten, output byte-identical to AMD's; S = threads per cell (1, 2, 4), each takes 1/S of the output channels of every layer, exchanged through groupshared memory
ByteAddressBuffer W : register(t18); RWByteAddressBuffer M : register(u11);
#if PASS == 7
#define W1 33024
#define IN 49958592
#define OUT 58349248
#define SH1 7
#define SH2 7
#define RA(q) 0.03125f
#define RB 0.000244140625f
#define RC(q) (q < 8 ? 32.0f : 16.0f)
#elif PASS == 8
#define W1 54912
#define IN 58349248
#define OUT 49958592
#define SH1 9
#define SH2 6
#define RA(q) (q < 8 ? 0.03125f : 0.0625f)
#define RB 0.000244140625f
#define RC(q) 16.0f
#else
#define W1 76800
#define IN 49958592
#define SH1 8
#define SH2 7
#define RA(q) 0.0625f
#define RB 0.00048828125f
#define RC(q) 16.0f
cbuffer CsTensorSizes : register(b0) { uint4 ts[17]; };
#endif
#define PL 2097664
#define ROW 7712
#ifndef S
#define S 1
#endif
int rs(int v, int n) { return (v + ((1 << (n - 1)) - 1) + ((v >> n) & 1)) >> n; }
int4 rs4(int4 v, int n) { return int4(rs(v.x, n), rs(v.y, n), rs(v.z, n), rs(v.w, n)); }
#define ROWV(acc, vv, wt) acc = dot4add_i8packed(vv.x, wt.x, acc); acc = dot4add_i8packed(vv.y, wt.y, acc); acc = dot4add_i8packed(vv.z, wt.z, acc); acc = dot4add_i8packed(vv.w, wt.w, acc);
#define ROWA(acc, A, wt) acc = dot4add_i8packed(A[4 * k], wt.x, acc); acc = dot4add_i8packed(A[4 * k + 1], wt.y, acc); acc = dot4add_i8packed(A[4 * k + 2], wt.z, acc); acc = dot4add_i8packed(A[4 * k + 3], wt.w, acc);
#define ROWS(A) ROWA(s.x, A, w0) ROWA(s.y, A, w1) ROWA(s.z, A, w2) ROWA(s.w, A, w3)
#if S > 1
groupshared uint g1[64][8]; groupshared uint g2[64][32];
#if PASS == 9
groupshared uint g3[64][16];
#endif
[WaveSize(64)]
#endif
[numthreads(64, 1, S)]
void main(uint3 d : SV_DispatchThreadID, uint gi : SV_GroupIndex) {
#if S > 1
    uint z = WaveReadLaneFirst(d.z), c = gi & 63;
#else
    uint z = 0, c = 0;
#endif
    bool ok = d.x < 480 && d.y < 270; uint a0 = IN + d.y * ROW + d.x * 16, q, i, k, t;
#if S == 1
    if (!ok) return;
#endif
    uint X[16]; 
    if (ok) for (q = z * (8 / S); q < (z + 1) * (8 / S); q++) {                                    // L1: grouped 3x3
        int4 s = W.Load<int4>(W1 + 4608 + 16 * q);
        [unroll] for (t = 0; t < 9; t++) { uint4 v = M.Load4(a0 + (q >> 2) * PL + (t / 3) * ROW + (t % 3) * 16);
            uint4 w0 = W.Load4(W1 + 512 * t + 64 * q), w1 = W.Load4(W1 + 512 * t + 64 * q + 16), w2 = W.Load4(W1 + 512 * t + 64 * q + 32), w3 = W.Load4(W1 + 512 * t + 64 * q + 48); ROWV(s.x, v, w0) ROWV(s.y, v, w1) ROWV(s.z, v, w2) ROWV(s.w, v, w3) }
        uint p = pack_clamp_s8(rs4(s, SH1));
#if S == 1
        X[q] = p;
#else
        g1[c][q] = p;
#endif
    }
#if S > 1
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (i = 0; i < 8; i++) X[i] = g1[c][i];
#endif
    if (ok) { uint4 e = M.Load4(a0 + 2 * PL + ROW + 16), f = M.Load4(a0 + 3 * PL + ROW + 16); X[8] = e.x; X[9] = e.y; X[10] = e.z; X[11] = e.w; X[12] = f.x; X[13] = f.y; X[14] = f.z; X[15] = f.w; }
    uint Y[32];
    if (ok) for (q = z * (32 / S); q < (z + 1) * (32 / S); q++) {                                  // L2: 1x1 64 -> 128
        int4 s = W.Load<int4>(W1 + 12928 + 16 * q);
        [unroll] for (k = 0; k < 4; k++) { uint4 w0 = W.Load4(W1 + 4736 + 64 * (4 * q) + 16 * k), w1 = W.Load4(W1 + 4736 + 64 * (4 * q + 1) + 16 * k), w2 = W.Load4(W1 + 4736 + 64 * (4 * q + 2) + 16 * k), w3 = W.Load4(W1 + 4736 + 64 * (4 * q + 3) + 16 * k); ROWS(X) }
        uint p = pack_clamp_s8(rs4(max(s, 0), SH2));
#if S == 1
        Y[q] = p;
#else
        g2[c][q] = p;
#endif
    }
#if S > 1
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (i = 0; i < 32; i++) Y[i] = g2[c][i];
#endif
    uint Z[16];
    if (ok) for (q = z * (16 / S); q < (z + 1) * (16 / S); q++) {                                  // L3: 1x1 128 -> 64, plus the input
        int4 s = W.Load<int4>(W1 + 21632 + 16 * q);
        [unroll] for (k = 0; k < 8; k++) { uint4 w0 = W.Load4(W1 + 13440 + 128 * (4 * q) + 16 * k), w1 = W.Load4(W1 + 13440 + 128 * (4 * q + 1) + 16 * k), w2 = W.Load4(W1 + 13440 + 128 * (4 * q + 2) + 16 * k), w3 = W.Load4(W1 + 13440 + 128 * (4 * q + 3) + 16 * k); ROWS(Y) }
        int4 v = unpack_s8s32(M.Load(a0 + (q >> 2) * PL + ROW + 16 + 4 * (q & 3)));
        float4 r = round((float4(v) * RA(q) + float4(s) * RB) * RC(q));
        uint pk = pack_clamp_s8(int4(int16_t4(r)));
#if PASS != 9
        M.Store(OUT + (q >> 2) * PL + (d.y + 1) * ROW + (d.x + 1) * 16 + 4 * (q & 3), pk);
#elif S == 1
        Z[q] = pk;
#else
        g3[c][q] = pk;
#endif
    }
#if PASS == 9
#if S > 1
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (i = 0; i < 16; i++) Z[i] = g3[c][i];
#endif
    if (ok && d.x < ts[9].x && d.y < ts[9].y) for (uint n = z * (32 / S); n < (z + 1) * (32 / S); n++) {          // L4: 1x1 64 -> 4 sub-pixels x 32 at level 2, plus the skip input
        uint sy = n >> 4, sx = (n >> 3) & 1; q = n & 7; int4 s = W.Load<int4>(106880 + 16 * q); uint o = 98688 + 4096 * sy + 2048 * sx + 256 * q;
        [unroll] for (k = 0; k < 4; k++) { uint4 w0 = W.Load4(o + 16 * k), w1 = W.Load4(o + 64 + 16 * k), w2 = W.Load4(o + 128 + 16 * k), w3 = W.Load4(o + 192 + 16 * k); ROWS(Z) }
        uint px = 2 * d.x + sx, py = 2 * d.y + sy, b = (q >> 2) * 8342464 + (py + 1) * 15392 + (px + 1) * 16 + 4 * (q & 3);
        int4 v = unpack_s8s32(M.Load(33273664 + b)); float4 r = round((float4(v) * 0.03125f + float4(s) * 0.0001220703125f) * 16.0f);
        M.Store(58349248 + b, pack_clamp_s8(int4(int16_t4(r))));
    }
#endif
}
