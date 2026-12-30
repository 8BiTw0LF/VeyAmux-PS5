// A picture that is smaller than its place on the screen, enlarged along its edges instead of across them: Snapdragon Game Super Resolution 1
// (one pass, with the edges' direction; less strong than there, 1.2 for 2: closest to the large picture), written in GLSL for VeyAmux after Qualcomm's sgsr1_mobile.h (https://github.com/SnapdragonStudios/snapdragon-gsr).
/*
Copyright (c) 2023, Qualcomm Innovation Center, Inc. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
   this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its contributors
   may be used to endorse or promote products derived from this software
   without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.

SPDX-License-Identifier: BSD-3-Clause
*/
float lanczos(float x) { float a = x - 4., b = x * a - a; return b * a * a; }
void weigh(inout vec2 sum, vec2 d, float c, float sharp, vec2 along) {
    float e = d.x * along.y + d.y * along.x, w = lanczos(dot(d, d) + e * e * (clamp(c * c * sharp, 0., 1.) * .7 - 1.)); sum += vec2(w, w * c);
}
// uv: the place; plain: what the picture has there without all this
vec3 enlarge(sampler2D s, vec2 uv, vec3 plain) {
    ivec2 size = textureSize(s, 0), last = size - 1; vec2 at = uv * vec2(size) - .5, base = floor(at), p = at - base; ivec2 b = ivec2(base);
    #define T(x, y) texelFetch(s, clamp(b + ivec2(x, y), ivec2(0), last), 0).g
    float a = T(0, 0), r = T(1, 0), c = T(0, 1), e = T(1, 1);
    if (abs(a - c) + abs(plain.g - a) + abs(plain.g - c) <= 8. / 255.) return plain;           // (nothing with an edge)
    float mean = (a + c + r + e) * .25; a -= mean; r -= mean; c -= mean; e -= mean;
    float n0 = T(0, -1) - mean, n1 = T(1, -1) - mean, s0 = T(0, 2) - mean, s1 = T(1, 2) - mean, w0 = T(-1, 0) - mean, w1 = T(-1, 1) - mean, e0 = T(2, 0) - mean, e1 = T(2, 1) - mean;
    #undef T
    float sharp = 10.14185 / (abs(a) + abs(r) + abs(c) + abs(e) + abs(n0) + abs(n1) + abs(s0) + abs(s1) + abs(w0) + abs(w1) + abs(e0) + abs(e1)); sharp *= sharp;
    vec2 along = vec2(e - a + r - c, e - a - r + c); along *= inversesqrt(dot(along, along) + 3.07574e-05);
    vec2 sum = vec2(0.);
    weigh(sum, p - vec2(0, -1), n0, sharp, along); weigh(sum, p - vec2(1, -1), n1, sharp, along); weigh(sum, p - vec2(1, 2), s1, sharp, along); weigh(sum, p - vec2(0, 2), s0, sharp, along);
    weigh(sum, p - vec2(-1, 1), w1, sharp, along); weigh(sum, p - vec2(0, 1), c, sharp, along); weigh(sum, p, a, sharp, along); weigh(sum, p - vec2(-1, 0), w0, sharp, along);
    weigh(sum, p - vec2(1, 1), e, sharp, along); weigh(sum, p - vec2(2, 1), e1, sharp, along); weigh(sum, p - vec2(2, 0), e0, sharp, along); weigh(sum, p - vec2(1, 0), r, sharp, along);
    float y = clamp(1.2 * sum.y / sum.x, min(min(a, c), min(r, e)), max(max(a, c), max(r, e)));
    return clamp(plain + (y - (plain.g - mean)), 0., 1.);
}
