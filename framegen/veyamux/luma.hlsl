// The brightness pyramid. mode 0: the picture -> a quarter of its size, each pixel the mean of 4 x 4 (four bilinear taps);
// mode 1: a level -> the next one, 2 x 2. With a root, as LxLuma: it brings out what is dark.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint dstW; uint dstH; uint srcW; uint srcH; uint mode; uint p0; uint p1; uint p2; };
TEX(float4, src, 1);
OUT(float, dst, 16);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= dstW || id.y >= dstH) return;
    const float2 inv = 1.0 / float2(srcW, srcH);
    if (mode == 0) {
        const float2 c = float2(id.xy) * 4.0 + 2.0;
        const float3 v = 0.25 * (AT(src, (c + float2(-1, -1)) * inv).rgb + AT(src, (c + float2(1, -1)) * inv).rgb + AT(src, (c + float2(-1, 1)) * inv).rgb + AT(src, (c + float2(1, 1)) * inv).rgb);
        dst[id.xy] = sqrt(max(dot(v, float3(0.2126, 0.7152, 0.0722)), 0.0));
        return;
    }
#ifdef FINE                                            // from half the size (2), or the whole (3): not in a game
    if (mode >= 2) { const float3 v = AT(src, (mode == 2 ? float2(id.xy) * 2.0 + 1.0 : float2(id.xy) + 0.5) * inv).rgb; dst[id.xy] = sqrt(max(dot(v, float3(0.2126, 0.7152, 0.0722)), 0.0)); return; }
#endif
    const int2 m = int2(srcW, srcH) - 1, s = int2(id.xy) * 2;
    dst[id.xy] = 0.25 * (src[min(s, m)].x + src[min(s + int2(1, 0), m)].x + src[min(s + int2(0, 1), m)].x + src[min(s + int2(1, 1), m)].x);
}
