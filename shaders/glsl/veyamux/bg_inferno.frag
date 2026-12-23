#version 440
// The Inferno theme's start screen: a stone hall over a river of lava. The hall's light was rendered once (tools/backgrounds)
// and lies in one picture: R what the lava lights, G what the fire bowls light, B where the lava is. Here the two lights
// flicker each on its own, the lava flows (its plane is found from the same camera), flames stand in the bowls and embers rise.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf { mat4 qt_Matrix; float qt_Opacity; float time; float aspect; };
layout(binding = 1) uniform sampler2D light;
layout(binding = 2) uniform sampler2D grain;     // tileable: R cracks, G and B soft noise

float h1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
float h2(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
// a black body's colours, from ember to white hot
vec3 heat(float t) { return vec3(smoothstep(0.0, 0.42, t) * 1.05, smoothstep(0.22, 0.95, t) * 0.80, smoothstep(0.62, 1.35, t) * 0.62); }

// the camera of render.cpp
const vec3 eye = vec3(0.5, 3.3, -3.4);
const vec3 fw = vec3(-0.028676, 0.057353, 0.997942);
const vec3 rt = vec3(0.999587, 0.0, 0.028724);
const vec3 up = vec3(0.001647, 0.998354, -0.057329);

void main() {
    // cover the window, cropping the picture as needed
    vec2 uv = qt_TexCoord0; const float pa = 16.0 / 9.0;
    if (aspect < pa) uv.x = 0.5 + (uv.x - 0.5) * aspect / pa; else uv.y = 0.5 + (uv.y - 0.5) * pa / aspect;
    vec2 s = vec2((uv.x - 0.5) * 2.0 * pa, 1.0 - 2.0 * uv.y);
    // hot air over the river
    vec2 wob = texture(grain, vec2(uv.x * 3.0, uv.y * 2.2 + time * 0.10)).gb - 0.5;
    float hot = smoothstep(0.30, 0.0, abs(uv.x - 0.5)) * smoothstep(0.30, 0.62, uv.y);
    vec3 b = texture(light, uv + wob * 0.0045 * hot).rgb;
    float lava = b.b, A = b.r * b.r, B = b.g * b.g;
    // the lights: the lava breathes slowly, the bowls flicker, left and right apart
    float br = 0.92 + 0.06 * sin(time * 0.9) + 0.05 * sin(time * 2.3 + uv.x * 5.0);
    float sd = uv.x < 0.5 ? 0.0 : 5.0;
    float fk = 0.80 + 0.12 * sin(time * 7.1 + sd) * sin(time * 3.3 + sd * 2.0) + 0.10 * sin(time * 12.7 + sd * 3.0) * sin(time * 1.9 + sd);
    vec3 col = vec3(1.0, 0.27, 0.065) * A * 1.55 * br + vec3(1.0, 0.50, 0.17) * B * 1.05 * fk;
    vec3 d = fw + rt * s.x + up * s.y;
    if (lava > 0.02 && d.y < -0.01) {
        float t = -eye.y / d.y; vec2 w = eye.xz + d.xz * t;
        vec2 fl = (texture(grain, w * 0.045 + vec2(0.0, time * 0.012)).gb - 0.5) * 0.10;
        float c1 = texture(grain, vec2(w.x * 0.17, w.y * 0.13 + time * 0.030) + fl).r;
        vec3 n2 = texture(grain, vec2(w.x * 0.29, w.y * 0.22 + time * 0.052) - fl).rgb;
        float hotv = c1 * 0.95 + n2.r * 0.40 + (n2.g - 0.5) * 0.55 + 0.20;
        hotv = mix(hotv, 0.80, smoothstep(9.0, 40.0, t));      // far away it runs together
        col = mix(col, heat(hotv) * (0.95 + 0.12 * br), lava);
    }
    // flames in the four nearest bowls on each side
    for (int i = 0; i < 8; ++i) {
        float sx = i < 4 ? -1.0 : 1.0; vec3 q = vec3(sx * 4.95, 3.22, float(i < 4 ? i : i - 4) * 6.5) - eye;
        float z = dot(q, fw); if (z < 0.5) continue;
        vec2 e = (s - vec2(dot(q, rt), dot(q, up)) / z) * z;   // metres from the bowl
        if (abs(e.x) > 1.0 || e.y < -0.7 || e.y > 1.7) continue;
        float hgt = e.y / 1.25, id = float(i) * 0.37;
        vec2 n = texture(grain, vec2(e.x * 0.22 + id, e.y * 0.20 - time * 0.42 + id)).gb - 0.5;
        vec2 m = texture(grain, vec2(e.x * 0.55 - id, e.y * 0.42 - time * 0.80)).gb - 0.5;   // (smaller tongues, faster)
        float x = abs(e.x + (n.x * 0.75 + m.x * 0.30) * smoothstep(0.0, 0.9, hgt)) / (0.36 * sqrt(max(1.0 - hgt * 0.80, 0.0)) + 0.03);
        float f = (1.0 - x) * 1.15 - hgt * 0.95 + (n.y * 1.1 + m.y * 0.9) * smoothstep(-0.05, 0.5, hgt) + 0.22;
        f *= smoothstep(-0.12, 0.03, e.y);
        float fog = exp(-z * 0.03);
        col += heat(clamp(f, 0.0, 1.3)) * smoothstep(0.0, 0.35, f) * fog;
        col += vec3(1.0, 0.36, 0.08) * exp(-dot(e - vec2(0.0, 0.35), e - vec2(0.0, 0.35)) * 3.2) * 0.22 * smoothstep(1.0, 0.45, abs(e.x)) * smoothstep(-0.7, -0.1, e.y) * smoothstep(1.7, 1.1, e.y) * fk * fog;
    }
    // embers: two layers rising and drifting
    for (int L = 0; L < 2; ++L) {
        float fL = float(L), sc = 7.0 + 6.0 * fL;
        vec2 g = vec2(uv.x * pa * sc + 0.35 * sin(time * 0.5 + uv.y * 5.0 + fL), uv.y * sc + time * (0.55 + 0.25 * fL));
        vec2 c = floor(g), f = g - c; float r = h2(c + fL * 31.0);
        if (r > 0.45) continue;
        vec2 o = vec2(0.2 + 0.6 * h2(c + 3.7), 0.2 + 0.6 * h2(c + 9.1));
        float dd = length(f - o), tw = 0.55 + 0.45 * sin(time * (3.0 + 6.0 * r) + r * 60.0);
        float a = exp(-dd * dd * 900.0) * 1.3 + exp(-dd * dd * 90.0) * 0.12;
        col += vec3(1.0, 0.42, 0.10) * a * tw * smoothstep(0.02, 0.75, uv.y) * smoothstep(0.62, 0.15, abs(uv.x - 0.5));
    }
    vec2 v = uv - 0.5; col *= 1.0 - 0.85 * dot(v, v);
    col = col * (2.51 * col + 0.03) / (col * (2.43 * col + 0.59) + 0.14);      // film curve
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.0)) * 0.86;
    col += (h2(gl_FragCoord.xy) - 0.5) / 200.0;
    fragColor = vec4(max(col, 0.0), 1.0) * qt_Opacity;
}
