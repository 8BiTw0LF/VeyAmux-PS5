// Where no motion explains the picture in between (between.hlsl with NETWORK leaves how badly in the fourth colour): the mean over 16 x 16
// pixels. Single pixels and thin edges do not count, a hand that is somewhere else altogether does.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; uint p0; uint p1; };        // of the picture
TEX(float4, made, 1);
OUT(float, doubt, 16);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    const float2 inv = 1.0 / float2(width, height); float d = 0.0;
    [unroll] for (int j = 0; j < 4; ++j) [unroll] for (int i = 0; i < 4; ++i) d += AT(made, (float2(id.xy) * 16.0 + float2(i, j) * 4.0 + 2.0) * inv).a;
    doubt[id.xy] = d / 16.0;
}
