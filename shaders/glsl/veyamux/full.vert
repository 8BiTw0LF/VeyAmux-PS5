#version 450
// one triangle over the whole target; location 0 is named as in VeyAmux's Qt shaders, which the backgrounds are
layout(location = 0) out vec2 uv;
void main() { uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0); }
