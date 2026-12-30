// Where a HUD is, roughly: one pixel for each 8 x 8 of still.hlsl's, 1 when any of them stands still for good, or when they lie in a flat part of a HUD: a heart, a plate, a thick letter.
// still.hlsl knows only edges for certain (a sky stands still too), so a flat place counts when what is held is around it. The last step (between.hlsl) looks closer only at the places marked here.
// It lies in the same small picture as cut.hlsl's answer, which comes afterwards and takes the first pixel.
#include "common.hlsli"
[[vk::binding(0)]] cbuffer P { uint width; uint height; uint across; uint down; };
TEX(float, stable, 1);
OUT(float, held, 16);
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= across || id.y >= down) return;
    const float2 size = float2(width, height), inv = 1.0 / size, at = float2(id.xy) * 8.0 + 1.0; float most = 0.0, middle = AT(stable, (at + 3.0) * inv);      // (each look is at the corner of four)
    [unroll] for (int j = 0; j < 4; ++j) [unroll] for (int i = 0; i < 4; ++i) most = max(most, AT(stable, (at + 2.0 * float2(i, j)) * inv));
    float answer = most > 0.12 ? 1.0 : 0.0;
    if (answer == 0.0 && middle > STILL) {           // flat, and still for a while: what is met first below, above, to the left and to the right?
        const int reach = int(height) * 128 / 2160; int met = 0, edges = 0, moves = 0;
        [loop] for (int way = 0; way < 4 && moves < 2; ++way) {
            const float2 go = way == 0 ? float2(0, 2) : way == 1 ? float2(0, -2) : way == 2 ? float2(-2, 0) : float2(2, 0); float2 q = at + 3.0;
            [loop] for (int k = 0; k < reach; ++k) {
                q += go; if (any(q < 1.0) || any(q > size - 1.0)) { ++edges; break; }      // the edge of the screen
                const float s = AT(stable, q * inv); if (s > 0.12) { ++met; break; } if (s < STILL) { ++moves; break; }
            }
        }
        if (met >= 3 || (met == 2 && edges == 2)) answer = 1.0;
    }
    held[id.xy] = answer;
}
