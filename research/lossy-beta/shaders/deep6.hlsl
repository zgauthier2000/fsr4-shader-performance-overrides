// SPDX-License-Identifier: GPL-2.0-or-later
// BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
// Deep6.hlsl (2026-12-01): 4.1.1 pass 6 (2x2 stride-2 convolution, 32 -> 64 channels) with S threads per cell, each 1/S of the output channels; output byte-identical to AMD's
ByteAddressBuffer W : register(t18); RWByteAddressBuffer M : register(u11);
#ifndef S
#define S 1
#endif
#define ROWV(acc, vv, wt) acc = dot4add_i8packed(vv.x, wt.x, acc); acc = dot4add_i8packed(vv.y, wt.y, acc); acc = dot4add_i8packed(vv.z, wt.z, acc); acc = dot4add_i8packed(vv.w, wt.w, acc);
#if S > 1
[WaveSize(64)]
#endif
[numthreads(64, 1, S)]
void main(uint3 d : SV_DispatchThreadID) {
#if S > 1
    uint z = WaveReadLaneFirst(d.z);
#else
    uint z = 0;
#endif
    if (d.x >= 480 || d.y >= 270) return;
    uint t, p; uint4 V[4][2];
    [unroll] for (t = 0; t < 4; t++) [unroll] for (p = 0; p < 2; p++) V[t][p] = M.Load4(33273664 + p * 8342464 + (2 * d.y + (t >> 1) + 1) * 15392 + (2 * d.x + (t & 1) + 1) * 16);
    for (uint q = z * (16 / S); q < (z + 1) * (16 / S); q++) {
        int4 s = W.Load<int4>(32768 + 16 * q);
        [unroll] for (t = 0; t < 4; t++) [unroll] for (p = 0; p < 2; p++) { uint o = 24576 + 2048 * t + 128 * q + 16 * p; uint4 w0 = W.Load4(o), w1 = W.Load4(o + 32), w2 = W.Load4(o + 64), w3 = W.Load4(o + 96); ROWV(s.x, V[t][p], w0) ROWV(s.y, V[t][p], w1) ROWV(s.z, V[t][p], w2) ROWV(s.w, V[t][p], w3) }
        M.Store(49958592 + (q >> 2) * 2097664 + (d.y + 1) * 7712 + (d.x + 1) * 16 + 4 * (q & 3), pack_clamp_s8(int4(int16_t4(round(float4(s) * 0.00390625f)))));
    }
}
