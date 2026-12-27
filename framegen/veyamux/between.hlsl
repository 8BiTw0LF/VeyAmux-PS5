// The picture between two of the game's (LxInterp, variant 4: only VeyAmux's own dense field). For a pixel y of the in-between picture:
// what is there half-way? The field's vector at the place it comes from (3 steps), then a few candidates that must match both pictures
// better; then both pictures along the winner, sharply sampled, and where they disagree the side whose field fits. What stands still
// over moving things (HUD) is kept as it is.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; float hudThreshold; uint iterations; float sigma; float sharpMax; float coarseScale; float early; float floorLevel; float fieldScale; uint coarseW; uint coarseH; float tf; float p0; float p1; float p2; };
#define tc (1.0 - tf)                              // how far back from the current picture
TEX(float4, cur, 1);
TEX(float4, prev, 2);
TEX(float4, back, 3);                              // the field, in its own pixels: times fieldScale
TEX(float4, coarseF, 4);                           // a coarser level of it: times coarseScale
TEX(float, stable, 5);                             // still.hlsl: count / 255
TEX(float, cut, 6);
#ifdef NETWORK                                         // MihawkGen's network beside it, as LxInterp with q0 5.4 (not in a game). p0, p1: its scale to pixels
TEX(float4, mhFlow, 7);                            // xy: to the previous picture, zw: to the current one
TEX(float4, mhMask, 8);                            // x: a logit, the previous one's weight
#define SURE 0.0
#else
#define SURE 1.0
#endif
OUT(float4, outImg, 16);

float2 Field(float2 uv) { return AT(back, uv).xy * fieldScale; }
float Lz(float x) { x = abs(x); if (x < 1e-4) return 1.0; if (x >= 2.0) return 0.0; const float px = 3.14159265 * x; return 2.0 * sin(px) * sin(px * 0.5) / (px * px); }
// Lanczos-2 with exact loads: what moves by part of a pixel does not get soft
float4 Sharp(bool now, float2 p) {
    const float2 c = floor(p - 0.5) + 0.5; const int2 ci = int2(c - 0.5), hi = int2(width, height) - 1;
    float wx[4], wy[4]; float sx = 0, sy = 0;
    [unroll] for (int i = 0; i < 4; ++i) { wx[i] = Lz(p.x - (c.x + float(i - 1))); sx += wx[i]; wy[i] = Lz(p.y - (c.y + float(i - 1))); sy += wy[i]; }
    float4 r = 0;
    [unroll] for (int j = 0; j < 4; ++j) {
        float4 row = 0;
        [unroll] for (int k = 0; k < 4; ++k) { const int2 q = clamp(ci + int2(k - 1, j - 1), int2(0, 0), hi); row += (now ? cur[q] : prev[q]) * wx[k]; }
        r += row * wy[j];
    }
    return max(r / (sx * sy), 0.0);
}
bool InBoth(float2 y, float2 v) { const float2 a = y - tc * v, b = y + tf * v, l = float2(width, height); return all(a >= 0.0) && all(a <= l) && all(b >= 0.0) && all(b <= l); }
float Diff(float3 a, float3 b) { const float3 d = abs(a - b); return max(max(d.r, d.g), d.b); }
bool HudStatic(int2 pix) {
    const float need = (hudThreshold - 0.5) / 255.0;
    if (stable[pix] >= need) return true;
    if (Diff(cur[pix].rgb, prev[pix].rgb) > 2.5 / 255.0) return false;
    const int2 lim = int2(width, height) - 1;
    [unroll] for (int j = -4; j <= 4; j += 2) [unroll] for (int i = -4; i <= 4; i += 2) if (stable[clamp(pix + int2(i, j), int2(0, 0), lim)] >= need) return true;
    return false;
}
float MatchCost(float2 y, float2 c, float2 inv) {
    float e = 0.0;
    [unroll] for (int k = 0; k < 5; ++k) {
        const float2 o = k == 0 ? float2(0, 0) : float2((k & 1) ? 1.5 : -1.5, (k & 2) ? 1.5 : -1.5);
        const float3 d = abs(AT(cur, (y - tc * c + o) * inv).rgb - AT(prev, (y + tf * c + o) * inv).rgb);
        e += (d.r + d.g + d.b) * (k == 0 ? 2.0 : 1.75);
    }
    return e;
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= width || id.y >= height) return;
    const int2 pix = int2(id.xy);
    if (cut[int2(0, 0)] > 0.5) { outImg[pix] = float4(cur[pix].rgb, SURE); return; }     // another scene: shown at once
    const float2 lim = float2(width, height), inv = 1.0 / lim, y = float2(pix) + 0.5;
    float2 v = Field(y * inv);
    [loop] for (uint i = 0; i < iterations; ++i) v = Field((y - tc * v) * inv);
    if (hudThreshold > 0.0 && dot(v, v) > 0.25 && HudStatic(pix)) { outImg[pix] = float4(cur[pix].rgb, SURE); return; }
    float2 best = v; float bestE = MatchCost(y, v, inv);
    if (bestE > early && InBoth(y, v)) {
        bestE *= sigma;
        const float2 cinv = 1.0 / float2(coarseW, coarseH), cy = y / coarseScale;
        [loop] for (int k = 0; k < 9; ++k) {
            float2 cnd;
            if (k < 5) { const float2 o = k == 0 ? float2(0, 0) : (k == 1 ? float2(1, 0) : (k == 2 ? float2(-1, 0) : (k == 3 ? float2(0, 1) : float2(0, -1)))); cnd = AT(coarseF, (floor(cy + o) + 0.5) * cinv).xy * coarseScale; }
            else { const float2 o = k == 5 ? float2(6, 0) : (k == 6 ? float2(-6, 0) : (k == 7 ? float2(0, 6) : float2(0, -6))); cnd = Field((y + o) * inv); }
            const float e = MatchCost(y, cnd, inv);
            if (e < bestE) { bestE = e; best = cnd; }
        }
    }
    v = best;
    const float2 qc = y - tc * v, qp = y + tf * v; const bool sharp = dot(v, v) < sharpMax;
    float4 a, b;
    if (sharp) { a = Sharp(true, qc); b = Sharp(false, qp); } else { a = AT(cur, qc * inv); b = AT(prev, qp * inv); }
    float4 c = lerp(b, a, tf);
    const float level = 0.5 * (dot(a.rgb, 1.0 / 3.0) + dot(b.rgb, 1.0 / 3.0)), dis = smoothstep(0.12, 0.45, Diff(a.rgb, b.rgb) / (level + floorLevel));
    if (dis > 0.0) c = lerp(c, length(Field(qc * inv) - v) <= length(Field(qp * inv) - v) ? a : b, dis);
    const bool aIn = all(qc >= 0.0) && all(qc <= lim), bIn = all(qp >= 0.0) && all(qp <= lim);
    if (aIn != bIn) c = aIn ? a : b;
#ifdef NETWORK
    float doubt = 0.0;                                 // for doubt.hlsl
    if (aIn == bIn) {                                             // its picture too, weighted by how well each one's motion explains the pixel: what only one of the two pictures has is guessed there, no ghost of both
        const float4 f = AT(mhFlow, y * inv) * float4(p0, p1, p0, p1); const float m = 1.0 / (1.0 + exp(-AT(mhMask, y * inv).x));
        const float4 other = lerp(Sharp(true, y + f.zw), Sharp(false, y + f.xy), m); float eV = 0.0, eM = 0.0;
        [unroll] for (int k = 0; k < 5; ++k) {
            const float2 o = k == 0 ? float2(0, 0) : float2((k & 1) ? 1.5 : -1.5, (k & 2) ? 1.5 : -1.5);
            const float3 dv = abs(AT(cur, (qc + o) * inv).rgb - AT(prev, (qp + o) * inv).rgb), dm = abs(AT(cur, (y + f.zw + o) * inv).rgb - AT(prev, (y + f.xy + o) * inv).rgb);
            eV += dv.r + dv.g + dv.b; eM += dm.r + dm.g + dm.b;
        }
        doubt = smoothstep(0.05, 0.14, min(eV, eM) / 15.0 / (0.35 + level));
        c = lerp(c, other, 1.0 / (1.0 + exp(clamp((eM - eV) / (0.4 * (0.2 + 0.5 * (eV + eM))), -30.0, 30.0))));
    }
#endif
#ifdef NETWORK
    outImg[pix] = float4(c.rgb, doubt);
#else
    outImg[pix] = float4(c.rgb, 1.0);
#endif
}
