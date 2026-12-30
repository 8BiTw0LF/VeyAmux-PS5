// The HUD lock's memory (LxStatic mode 0): for how many pictures in a row each pixel has not changed. Only pixels with an edge near
// them can count as part of a HUD: a flat area of a moving picture stays the same too, and needs no protection. What is part of one is 1 until it changes.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; float needFrames; uint p0; };
TEX(float4, cur, 1);
TEX(float4, prev, 2);
OUT(float, stable, 16);                            // R8: the count / 255
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= width || id.y >= height) return;
    const int2 p = int2(id.xy), lim = int2(width, height) - 1;
    const float3 d = abs(cur[p].rgb - prev[p].rgb);
    if (max(max(d.r, d.g), d.b) > 2.5 / 255.0) { stable[p] = 0.0; return; }
    float n = min(floor(stable[p] * 255.0 + 0.5) + 1.0, 255.0);
    if (n >= needFrames && n < needFrames + 0.5) {   // (the edge is asked for once: a HUD stays one, whatever moves behind it)
        float lo = 1.0, hi = 0.0;
        [unroll] for (int j = -1; j <= 1; ++j)
            [unroll] for (int i = -1; i <= 1; ++i) {
                const float l = dot(cur[clamp(p + int2(i, j), int2(0, 0), lim)].rgb, float3(0.299, 0.587, 0.114));
                lo = min(lo, l); hi = max(hi, l);
            }
        n = hi - lo < 0.12 ? needFrames - 1.0 : 255.0;
    }
    stable[p] = n / 255.0;
}
