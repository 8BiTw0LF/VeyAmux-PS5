// The picture as small as an old screen shows it: each pixel the mean of all it covers.
#include "common.hlsli"
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= dstW || id.y >= dstH) return;
    const float2 size = simSize / float2(dstW, dstH), from = float2(id.xy) * size; const int2 n = clamp(int2(ceil(size * 0.5)), 1, 6); const float2 each = size / float2(n); float3 sum = 0.0;
    [loop] for (int j = 0; j < n.y; ++j) [loop] for (int i = 0; i < n.x; ++i) sum += AT(src, (from + (float2(i, j) + 0.5) * each) * simInv).rgb;
    dst[id.xy] = float4(sum / float(n.x * n.y), 1.0);
}
