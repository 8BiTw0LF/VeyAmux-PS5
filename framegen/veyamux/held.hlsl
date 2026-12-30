// Where a HUD is, roughly: one pixel for each 8 x 8 of still.hlsl's, 1 when any of them stands still for good. The last step (between.hlsl) looks closer only there.
// It lies in the same small picture as cut.hlsl's answer, which comes afterwards and takes the first pixel.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; uint across; uint down; };
TEX(float, stable, 1);
OUT(float, held, 16);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= across || id.y >= down) return;
    const float2 inv = 1.0 / float2(width, height), at = float2(id.xy) * 8.0 + 1.0; float most = 0.0;      // (each look is at the corner of four)
    [unroll] for (int j = 0; j < 4; ++j) [unroll] for (int i = 0; i < 4; ++i) most = max(most, AT(stable, (at + 2.0 * float2(i, j)) * inv));
    held[id.xy] = most > 0.12 ? 1.0 : 0.0;
}
