#version 450
// The frame generation demo's scene: a drive down a neon street after rain. It is made to be hard to interpolate: fast
// lamps in front of slow houses, thin lines, a mirroring road and cars that change lanes. It only depends on `time`.
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf { mat4 m; float opacity; float time; float aspect; };
float h(float a) { return fract(sin(a * 127.1) * 43758.5453); }
float h(vec2 a) { return fract(sin(dot(a, vec2(12.9898, 78.233))) * 43758.5453); }
const float speed = 15.0;
vec3 neon(float i) { i = fract(i); return i < 0.34 ? vec3(1.0, 0.16, 0.55) : i < 0.67 ? vec3(0.10, 0.85, 1.0) : vec3(1.0, 0.50, 0.12); }

vec3 street(vec3 o, vec3 d) {                                     // everything but the road
    vec3 c = mix(vec3(0.034, 0.013, 0.066), vec3(0.004, 0.005, 0.018), smoothstep(0.0, 0.45, d.y)); float far = 1e5;
    vec2 m = vec2(d.x - 0.16, d.y - 0.27); c += vec3(0.85, 0.90, 1.0) * smoothstep(0.052, 0.050, length(m)) + vec3(0.20, 0.22, 0.35) * exp(-length(m) * 7.0);
    float side = d.x < 0.0 ? -1.0 : 1.0, t = (side * 10.0 - o.x) / d.x;
    if (t > 0.0 && t < 3000.0) {
        vec3 p = o + d * t; float cell = floor(p.z / 16.0), tall = 9.0 + 16.0 * h(cell * 2.0 + side), z = p.z - cell * 16.0;
        if (p.y < tall && z > 0.7) {
            far = t; vec3 wall = mix(vec3(0.045, 0.022, 0.065), vec3(0.020, 0.034, 0.066), h(cell + side * 7.0)); vec2 w = vec2(z / 2.55, p.y / 3.1), f = fract(w);
            float on = step(0.66, h(floor(w) + cell * 3.7 + side)), pane = step(0.2, f.x) * step(f.x, 0.8) * step(0.28, f.y) * step(f.y, 0.80);
            c = wall * (0.5 + 0.5 * p.y / tall) + pane * mix(vec3(0.02, 0.03, 0.06), mix(vec3(1.0, 0.72, 0.40), vec3(0.5, 0.8, 1.0), h(floor(w) * 1.7 + cell)) * 0.42, on * step(3.1, p.y));
            if (p.y < 3.1) c = wall + neon(h(cell * 5.0 + side)) * (0.35 * smoothstep(3.1, 0.4, p.y) + 0.55 * step(0.8, z) * step(z, 15.2) * step(0.5, p.y) * step(p.y, 2.5) * step(0.05, fract(z / 3.6)));
            vec3 tube = neon(h(cell * 3.0 + side * 2.0)); c += tube * (2.2 * smoothstep(0.10, 0.03, abs(p.y - 3.3)) + 0.5 * exp(-abs(p.y - 3.3) * 2.2) + 1.8 * smoothstep(0.10, 0.03, abs(p.y - tall + 0.3)));
            float sign = step(abs(z - 3.0), 0.75) * step(4.6, p.y) * step(p.y, 9.0); c = mix(c, vec3(0.02), sign * 0.8);
            c += neon(h(cell * 9.0 + side)) * sign * 2.0 * step(0.5, fract(p.y * 1.15)) * step(abs(z - 3.0), 0.45);
        }
        c = mix(vec3(0.030, 0.012, 0.060), c, exp(-far * 0.013));
    }
    // two cars ahead, changing lanes
    for (int i = 0; i < 2; ++i) {
        float zc = o.z + 13.0 + 11.0 * float(i) + 4.0 * sin(time * 0.7 + float(i) * 2.0), xc = (i == 0 ? 2.6 : -2.4) + 2.0 * sin(time * 0.55 + float(i) * 3.0); t = (zc - o.z) / d.z;
        if (t > 0.0 && t < far) { vec2 p = o.xy + d.xy * t - vec2(xc, 0.75); vec2 b = abs(p);
            if ((b.x < 0.98 && b.y < 0.42) || (b.x < 0.98 - (p.y - 0.4) * 0.75 && p.y > 0.0 && p.y < 0.88)) { far = t;
                c = vec3(0.03, 0.03, 0.05) + (p.y > 0.46 && p.y < 0.80 ? vec3(0.05, 0.10, 0.16) : vec3(0.0)); }
            c += vec3(1.0, 0.06, 0.05) * (2.6 * smoothstep(0.10, 0.05, length((b - vec2(0.72, 0.05)) * vec2(0.5, 1.4))) + 0.22 * exp(-length(b - vec2(0.72, 0.05)) * 3.0)); } }
    // lamps, the fastest things in the picture
    float first = floor(o.z / 14.0) + 1.0;
    for (int i = 5; i >= 0; --i) { float z = (first + float(i)) * 14.0; t = (z - o.z) / d.z; if (t < 0.0 || t > far) continue;
        vec2 p = o.xy + d.xy * t; float s = p.x < 0.0 ? -1.0 : 1.0; p.x = abs(p.x); vec3 l = s < 0.0 ? vec3(1.0, 0.30, 0.65) : vec3(0.25, 0.80, 1.0);
        float pole = max(abs(p.x - 6.6) - 0.09, p.y - 6.0), arm = max(abs(p.y - 6.0) - 0.08, abs(p.x - 5.8) - 0.85), k = exp(-t * 0.012);
        if (min(pole, arm) < 0.0) c = vec3(0.025, 0.02, 0.04); float q = length((p - vec2(5.1, 5.85)) * vec2(1.0, 2.2)); c += l * k * (3.0 * smoothstep(0.42, 0.25, q) + 0.5 * exp(-q * 1.6)); }
    return c;
}
void main() {
    vec2 s = (uv - 0.5) * vec2(aspect, -1.0) * 2.0; vec3 o = vec3(0.6 * sin(time * 0.31), 1.65 + 0.03 * sin(time * 5.0), time * speed);
    float yaw = 0.05 * sin(time * 0.43), roll = 0.02 * sin(time * 0.31 + 1.0); s = mat2(cos(roll), sin(roll), -sin(roll), cos(roll)) * s;
    vec3 d = normalize(vec3(s.x + yaw * 1.6, s.y + 0.16, 1.55)); vec3 c;
    if (d.y < -0.0005) {
        float t = -o.y / d.y; vec3 p = o + d * t; float fog = exp(-t * 0.011);
        float wet = 0.55 + 0.45 * sin(p.z * 0.37 + sin(p.x * 0.9)) * sin(p.x * 0.55 + p.z * 0.11); vec3 r = vec3(d.x + 0.010 * sin(p.z * 7.0 + p.x * 5.0), -d.y, d.z);
        float lane = step(abs(abs(p.x) - 0.0), 0.09) * step(fract(p.z / 6.0), 0.5) + step(abs(abs(p.x) - 4.9), 0.08), curb = smoothstep(5.6, 5.7, abs(p.x));
        c = mix(vec3(0.020, 0.018, 0.032), vec3(0.055, 0.045, 0.075), curb) + 0.35 * lane * fog;
        c = mix(vec3(0.030, 0.012, 0.060), c + street(p + vec3(0.0, 0.001, 0.0), normalize(r)) * (0.10 + 0.55 * wet) * (0.35 + 0.65 * pow(1.0 - max(-d.y, 0.0), 4.0)), fog);
    } else c = street(o, d);
    c *= 1.0 - 0.25 * dot(uv - 0.5, uv - 0.5); c *= 0.95; c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14);
    fragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
