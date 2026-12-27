// The last word on the picture in between: where doubt.hlsl found that no motion fits, the film's own earlier picture stays, so that something
// too fast to follow is shown as often as the film has it, and leaves no ghost.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; uint p0; uint p1; };
TEX(float4, made, 1);
TEX(float4, prev, 2);
TEX(float, doubt, 3);
OUT(float4, outImg, 16);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= width || id.y >= height) return;
    const float2 inv = 16.0 / (float2((width + 15) / 16, (height + 15) / 16) * 16.0), uv = (float2(id.xy) + 0.5) / 16.0 * inv; float d = 0.0;
    [unroll] for (int j = -1; j <= 1; ++j) [unroll] for (int i = -1; i <= 1; ++i) d = max(d, AT(doubt, uv + float2(i, j) * 1.5 * inv) * (i == 0 && j == 0 ? 1.0 : i == 0 || j == 0 ? 0.9 : 0.8));
    outImg[id.xy] = float4(lerp(made[id.xy].rgb, prev[id.xy].rgb, smoothstep(0.22, 0.45, d)), 1.0);
}
