// The small panel with the pictures a second, over a finished picture: 128 x 32 dots, each `scale` pixels wide. What it says is drawn by the helper (panel.c), two bits
// a dot: 0 behind, 1 white, 2 green, 3 magenta (colours that stay the same whichever way round a game has its red and blue).
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint left; uint top; uint scale; float light; uint4 dots[64]; };
OUT(float4, dst, 16);
uint Dot(uint2 p, uint plane) { const uint w = plane * 128 + p.y * 4 + (p.x >> 5); return (dots[w >> 2][w & 3] >> (p.x & 31)) & 1; }
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    const uint2 p = id.xy / scale; if (p.x >= 128 || p.y >= 32) return;
    const uint c = Dot(p, 0) + Dot(p, 1) * 2; const float3 is = c == 0 ? float3(0.03, 0.03, 0.03) : c == 1 ? float3(1, 1, 1) : c == 2 ? float3(0.25, 1, 0.35) : float3(1, 0.2, 1);
    dst[uint2(left, top) + id.xy] = float4(is * light, 1);
}
