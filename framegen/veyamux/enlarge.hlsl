// A game's picture made as large as the screen, along its edges instead of across them: Snapdragon Game Super Resolution 1 (Qualcomm, BSD-3-Clause:
// shaders/glsl/veyamux/sgsr-LICENSE.txt), the same as for films (shaders/glsl/veyamux/sgsr.glsl). For PS4 games, which draw 1920 x 1080 most often.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint fromW; uint fromH; uint toW; uint toH; };
TEX(float4, src, 1);
OUT(float4, dst, 16);
float lanczos(float x) { const float a = x - 4.0, b = x * a - a; return b * a * a; }
void weigh(inout float2 sum, float2 d, float c, float sharp, float2 along) { const float e = d.x * along.y + d.y * along.x, w = lanczos(dot(d, d) + e * e * (saturate(c * c * sharp) * 0.7 - 1.0)); sum += float2(w, w * c); }
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= toW || id.y >= toH) return;
    const float2 size = float2(fromW, fromH), inv = 1.0 / size, uv = (float2(id.xy) + 0.5) / float2(toW, toH), at = uv * size - 0.5, base = floor(at), p = at - base; const float4 plain = AT(src, uv);
    #define T(x, y) AT(src, (base + float2(x, y) + 0.5) * inv).g
    float a = T(0, 0), r = T(1, 0), c = T(0, 1), e = T(1, 1); float3 to = plain.rgb;
    if (abs(a - c) + abs(plain.g - a) + abs(plain.g - c) > 8.0 / 255.0) {
        const float mean = (a + c + r + e) * 0.25; a -= mean; r -= mean; c -= mean; e -= mean;
        const float n0 = T(0, -1) - mean, n1 = T(1, -1) - mean, s0 = T(0, 2) - mean, s1 = T(1, 2) - mean, w0 = T(-1, 0) - mean, w1 = T(-1, 1) - mean, e0 = T(2, 0) - mean, e1 = T(2, 1) - mean;
        float sharp = 10.14185 / (abs(a) + abs(r) + abs(c) + abs(e) + abs(n0) + abs(n1) + abs(s0) + abs(s1) + abs(w0) + abs(w1) + abs(e0) + abs(e1)); sharp *= sharp;
        float2 along = float2(e - a + r - c, e - a - r + c); along *= rsqrt(dot(along, along) + 3.07574e-05); float2 sum = 0.0;
        weigh(sum, p - float2(0, -1), n0, sharp, along); weigh(sum, p - float2(1, -1), n1, sharp, along); weigh(sum, p - float2(1, 2), s1, sharp, along); weigh(sum, p - float2(0, 2), s0, sharp, along);
        weigh(sum, p - float2(-1, 1), w1, sharp, along); weigh(sum, p - float2(0, 1), c, sharp, along); weigh(sum, p, a, sharp, along); weigh(sum, p - float2(-1, 0), w0, sharp, along);
        weigh(sum, p - float2(1, 1), e, sharp, along); weigh(sum, p - float2(2, 1), e1, sharp, along); weigh(sum, p - float2(2, 0), e0, sharp, along); weigh(sum, p - float2(1, 0), r, sharp, along);
        const float y = clamp(1.2 * sum.y / sum.x, min(min(a, c), min(r, e)), max(max(a, c), max(r, e))); to = saturate(plain.rgb + (y - (plain.g - mean)));
    }
    dst[id.xy] = float4(to, 1.0);
}
