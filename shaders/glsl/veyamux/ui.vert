#version 450
#extension GL_GOOGLE_include_directive : require
#include "ui.glsl"
layout(std430, binding = 0) readonly buffer Quads { Quad q[]; };
layout(location = 0) out vec2 local;       // units from the rectangle's middle
layout(location = 1) out vec2 uv;
layout(location = 2) flat out int id;
void main() {
    Quad a = q[gl_InstanceIndex]; vec2 c = vec2(gl_VertexIndex & 1, (0x32 >> gl_VertexIndex) & 1);   // 0,1,2 2,1,3 as two triangles
    c = vec2[6](vec2(0,0), vec2(1,0), vec2(0,1), vec2(0,1), vec2(1,0), vec2(1,1))[gl_VertexIndex];
    vec2 grow = vec2(int(a.p.w) == 4 ? a.p.z * 3.0 : 0.0), at = a.rect.xy - grow + c * (a.rect.zw + 2.0 * grow);
    local = at - a.rect.xy - 0.5 * a.rect.zw; uv = mix(a.uv.xy, a.uv.zw, c); id = gl_InstanceIndex;
    gl_Position = vec4(at / vec2(960.0, 540.0) - 1.0, 0.0, 1.0);
}
