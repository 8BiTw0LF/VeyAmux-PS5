#version 450
#extension GL_GOOGLE_include_directive : require
#include "colour.glsl"
// The whole picture as an HDR screen gets it: 10 bits, BT.2020, PQ. (app/screen.h)
layout(binding = 1) uniform sampler2D picture;
layout(push_constant) uniform Numbers { float white, above, deep, spare; } n;      // white: how bright an ordinary picture's white is, in nits
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
void main() {
    vec3 c = toPq(max(widen(straight(texelFetch(picture, ivec2(gl_FragCoord.xy), 0).rgb)), 0.) * n.white);
    c += (fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(.06711056, .00583715)))) - .5) / 1023.;      // (no bands in dark skies)
    o = vec4(clamp(c, 0., 1.), 1.);
}
