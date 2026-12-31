#version 450
#extension GL_GOOGLE_include_directive : require
#include "ui.glsl"
#include "sgsr.glsl"
#include "colour.glsl"
layout(std430, binding = 0) readonly buffer Quads { Quad q[]; };
layout(binding = 1) uniform sampler2D atlas;          // distance fields: text and icons, 0.5 on the edge
layout(binding = 2) uniform sampler2D backdrop;       // the theme's moving picture
layout(binding = 3) uniform sampler2DArray covers;    // the games' pictures
layout(binding = 4) uniform sampler2DArray logos;
layout(binding = 5) uniform sampler2D pictureA;       // the frame generation demo: the real frame, and what is shown
layout(binding = 6) uniform sampler2D pictureB;
layout(push_constant) uniform Numbers { float white, above, deep, spare; } n;      // white: 0 on an ordinary screen, else its nits; above: how much brighter than white light in an ordinary picture gets; deep: pictureB is HDR (PQ)
layout(location = 0) in vec2 local;
layout(location = 1) in vec2 uv;
layout(location = 2) flat in int id;
layout(location = 0) out vec4 o;

float box(vec2 p, vec2 b, float r) { vec2 d = abs(p) - b + r; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r; }
// an ordinary picture on an HDR screen: as it is up to about half, and what shines gets the room above white; all three alike, so that the colour stays
vec3 shine(vec3 c) { return n.above > 1.0 ? c * pow(1.0 + (n.above - 1.0) * pow(clamp(max(c.r, max(c.g, c.b)), 0.0, 1.0), 5.5), 1.0 / 2.2) : c; }
void main() {
    Quad a = q[id]; int kind = int(a.p.w); float px = max(fwidth(local.x), 1e-4);
    if (kind == 0) {                                  // text or an icon; c1 is its outline
        float d = (texture(atlas, uv).r - 0.5) * a.p.z / px;      // pixels inside (p.z: units for the whole field)
        float ink = clamp(d + 0.5, 0.0, 1.0), line = a.p.y > 0.0 ? smoothstep(0.0, 1.0, (d + a.p.y / px) / (0.5 * a.p.y / px + 1.0)) : 0.0;
        vec4 c = mix(vec4(a.c1.rgb, a.c1.a * line), a.c0, ink); c.a = mix(a.c1.a * line, a.c0.a, ink); o = c;
        if (o.a <= 0.002) discard; return;
    }
    float d = box(local, 0.5 * a.rect.zw, min(a.p.x, 0.5 * min(a.rect.z, a.rect.w)));
    vec2 t = local / a.rect.zw + 0.5; float cover = clamp(0.5 - d / px, 0.0, 1.0);
    if (kind == 1) o = mix(a.c0, a.c1, t.y);
    else if (kind == 2) o = mix(a.c0, a.c1, t.x);
    else if (kind == 3) { o = a.c0; cover *= clamp(0.5 + (d + a.p.y) / px, 0.0, 1.0); }                 // a line along the inside of the edge
    else if (kind == 4) { o = a.c0; float g = max(abs(d) - 0.5 * a.p.y, 0.0) / a.p.z; cover = exp(-g * g * 1.4); }   // light around the edge
    else if (kind == 5) o = texture(covers, vec3(uv, a.p.y)) * a.c0;
    else if (kind == 6) o = texture(logos, vec3(uv, a.p.y)) * a.c0;
    else if (kind == 7) o = vec4(shine(texture(backdrop, uv).rgb) * a.c0.rgb, a.c0.a);
    else if (kind == 8) o = vec4(shine(texture(pictureA, uv).rgb), a.c0.a);
    else { vec3 c = texture(pictureB, uv).rgb; vec2 step1 = fwidth(uv) * vec2(textureSize(pictureB, 0)); if (a.p.y > 0.5 && max(step1.x, step1.y) < 0.97) c = enlarge(pictureB, uv, c); c = n.deep > 0.5 ? curve(narrow(fromPq(c)) / n.white) : shine(c); o = vec4(c, a.c0.a); }      // (p.y: a film or a stream)
    o.a *= cover;
}
