// Anti-flicker (VeyAmux for Linux, LxDeflicker): calms pixels that go on and off between pictures (thin lines, fences, leaves) before the frame
// generation sees them. The two pictures before are brought to this one's places with the motion that is known already; where the brightness goes
// up and down again by more than a threshold, and only there, the three are averaged 1-2-1, held to what this picture has around the pixel, so that
// a wrong motion cannot drag anything along. No delay. The pictures are in the screen's codes, so no root is needed as there.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; float threshold; float strength; uint history; float fieldScale; uint p1; uint p2; };
TEX(float4, cur, 1);
TEX(float4, prevIn, 2);
TEX(float4, prevAl, 3);                            // the one before, already at prevIn's places
TEX(float4, motion, 4);
TEX(float4, prevPrev, 5);                          // the one before, as it was
OUT(float4, dst, 16);
OUT(float4, nextAl, 17);
float Luma(float3 p) { return dot(p, float3(0.2126, 0.7152, 0.0722)); }
void Candidate(float3 c, float3 a, float3 b, float trust, out float w, out float3 m, out float amp) {
    const float d1 = Luma(c) - Luma(a), d2 = Luma(a) - Luma(b); amp = min(abs(d1), abs(d2));
    const float again = saturate(1.0 - abs(Luma(c) - Luma(b)) / max(amp, 1e-4));
    w = d1 * d2 < 0.0 ? smoothstep(threshold, threshold * 2.0, amp) * again * trust : 0.0; m = 0.25 * c + 0.5 * a + 0.25 * b;
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= width || id.y >= height) return;
    const int2 p = int2(id.xy), hi = int2(width, height) - 1; const float2 inv = 1.0 / float2(width, height), y = float2(p) + 0.5; const float4 c = cur[p];
    const float3 v = AT(motion, y * inv).xyz * float3(fieldScale, fieldScale, 1.0); const float2 q = y + v.xy;
    if (history == 0 || any(q < 0.0) || any(q > float2(width, height))) { nextAl[p] = history == 0 ? AT(prevIn, clamp(q * inv, 0.0, 1.0)) : c; dst[p] = c; return; }
    const float4 a = AT(prevIn, q * inv); nextAl[p] = a; const float far = length(v.xy);
    float3 m, m0; float w, w0, amp, amp0;
    Candidate(c.rgb, a.rgb, AT(prevAl, q * inv).rgb, saturate(max(v.z * 1.5, 1.0 - far / 1.5)) * saturate(1.5 - far / 8.0), w, m, amp);
    // and as if it stood still, where what is around it does: flicker itself looks like motion
    float still = far;
    [unroll] for (int k = 0; k < 8; ++k) { const float2 o = float2(k == 0 || k == 3 || k == 5 ? -3 : (k == 1 || k == 6 ? 0 : 3), k < 3 ? -3 : (k < 5 ? 0 : 3)) * max(1.0, fieldScale * 0.5); still = min(still, length(AT(motion, (y + o) * inv).xy) * fieldScale); }
    Candidate(c.rgb, prevIn[p].rgb, prevPrev[p].rgb, saturate(1.5 - still), w0, m0, amp0);
    if (w0 > w) { w = w0; m = m0; amp = amp0; }
    if (w <= 0.0) { dst[p] = c; return; }
    float3 lo = 1e9, up = -1e9;
    [unroll] for (int j = -1; j <= 1; ++j) [unroll] for (int i = -1; i <= 1; ++i) { const float3 n = cur[clamp(p + int2(i, j), int2(0, 0), hi)].rgb; lo = min(lo, n); up = max(up, n); }
    dst[p] = float4(lerp(c.rgb, clamp(m, lo - 0.5 * amp, up + 0.5 * amp), w * strength), 1.0);
}
