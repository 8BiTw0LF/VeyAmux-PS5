#version 450
#extension GL_GOOGLE_include_directive : require
#include "ui.glsl"
layout(std430, binding = 0) readonly buffer Quads { Quad q[]; };
layout(binding = 1) uniform sampler2D atlas;          // distance fields: text and icons, 0.5 on the edge
layout(binding = 2) uniform sampler2D backdrop;       // the theme's moving picture
layout(binding = 3) uniform sampler2DArray covers;    // the games' pictures
layout(binding = 4) uniform sampler2DArray logos;
layout(binding = 5) uniform sampler2D pictureA;       // the frame generation demo: the real frame, and what is shown
layout(binding = 6) uniform sampler2D pictureB;
layout(location = 0) in vec2 local;
layout(location = 1) in vec2 uv;
layout(location = 2) flat in int id;
layout(location = 0) out vec4 o;

float box(vec2 p, vec2 b, float r) { vec2 d = abs(p) - b + r; return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - r; }
// Picture B on an old television: a slightly round glass, a beam that draws a.p.y lines and grows wider where it is bright, and
// the red, green and blue dots it lights.
vec3 tube(vec2 at, float lines, float px) {
    vec2 c = at * 2.0 - 1.0; c *= 1.0 + c.yx * c.yx * vec2(0.012, 0.018);
    vec2 edge = smoothstep(vec2(1.0), vec2(0.994), abs(c)); at = c * 0.5 + 0.5;
    float line = at.y * lines, row = floor(line); vec3 sum = vec3(0.0);
    for (float k = -1.0; k <= 1.0; ++k) {
        vec3 v = textureLod(pictureB, vec2(at.x, (row + k + 0.5) / lines), 0.0).rgb; v *= v;
        vec3 wide = mix(vec3(0.24), vec3(0.40), sqrt(v)); float d = line - row - k - 0.5;
        sum += v * exp(-0.5 * d * d / (wide * wide)) * (0.30 / wide + 0.35);
    }
    float dots = max(1.0, floor(0.5 / px + 0.5)); int m = int(mod(floor(gl_FragCoord.x / dots), 3.0));    // (as wide at 1080 lines as at 2160)
    vec3 mask = vec3(0.80); mask[m] = 1.36;
    vec3 v = sum * mask * 1.06; v = v / (1.0 + max(max(v.r, max(v.g, v.b)) - 0.8, 0.0) * 0.6);
    return sqrt(clamp(v, 0.0, 1.0)) * edge.x * edge.y * (1.0 - 0.10 * dot(c, c));
}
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
    else if (kind == 7) o = vec4(texture(backdrop, uv).rgb * a.c0.rgb, a.c0.a);
    else if (kind == 8) o = vec4(texture(pictureA, uv).rgb, a.c0.a);
    else if (kind == 9) o = vec4(texture(pictureB, uv).rgb, a.c0.a);
    else o = vec4(tube(uv, a.p.y, px) * a.c0.rgb, a.c0.a);
    o.a *= cover;
}
