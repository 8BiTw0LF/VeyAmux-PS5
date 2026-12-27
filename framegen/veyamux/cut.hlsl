// A camera cut: 192 points spread over the picture are compared along their motion, and in place, by correlation (which does not mind a
// flash or a fade). LxInterp does this only after AMD's histograms have raised a flag; here it is a pass of its own, for every picture.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; float fieldScale; uint p0; };
TEX(float4, cur, 1);
TEX(float4, prev, 2);
TEX(float4, back, 3);
OUT(float, cut, 16);                               // 1 x 1: 1 = another scene
#define POINTS 192
groupshared float3 at[POINTS];
float Grey(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
[numthreads(64, 1, 1)]
void main(uint gi : SV_GroupIndex) {
    [unroll] for (uint n = gi; n < POINTS; n += 64) {
        const float2 uv = (float2(n % 16, n / 16) + 0.5) / float2(16.0, 12.0);
        const float2 v = AT(back, uv).xy * fieldScale / float2(width, height);
        at[n] = float3(Grey(AT(cur, uv).rgb), Grey(AT(prev, uv + v).rgb), Grey(AT(prev, uv).rgb));
    }
    GroupMemoryBarrierWithGroupSync();
    if (gi != 0) return;
    float3 mean = 0.0;
    [loop] for (uint i = 0; i < POINTS; ++i) mean += at[i];
    mean /= float(POINTS);
    float aa = 0.0, bb = 0.0, cc = 0.0, ab = 0.0, ac = 0.0;
    [loop] for (uint k = 0; k < POINTS; ++k) { const float3 d = at[k] - mean; aa += d.x * d.x; bb += d.y * d.y; cc += d.z * d.z; ab += d.x * d.y; ac += d.x * d.z; }
    const float most = max(ab / sqrt(max(aa * bb, 1e-12)), ac / sqrt(max(aa * cc, 1e-12)));
    // (a picture without any contrast, like a black one, says nothing: not a cut)
    cut[uint2(0, 0)] = most > 0.7 || aa < 0.02 || max(bb, cc) < 0.02 ? 0.0 : 1.0;
}
