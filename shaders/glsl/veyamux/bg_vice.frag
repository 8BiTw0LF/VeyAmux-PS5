#version 440
// The Vice theme's start screen: a seaside street on a rainy, windy night (rendered once by tools/backgrounds/vice.cpp).
//  - What the pink, the cyan and the gold signs light lies in a picture of its own, one colour channel each: the sign, its
//    glow on the walls and its reflection in the flooded road. A sign that stutters therefore does so in all three at once.
//  - One gusty wind moves everything: the palms (two layers, near and far), the clouds, the rain's slant and the water.
//  - The sky is drawn here: torn clouds passing a full moon. Drops leave rings that bend the reflections in the road.
// The pictures hold light as its cube root (more steps in the dark), up to 4 times white.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf { mat4 qt_Matrix; float qt_Opacity; float time; float aspect; };
layout(binding = 1) uniform sampler2D street;
layout(binding = 2) uniform sampler2D signs;     // R pink, G cyan, B gold
layout(binding = 3) uniform sampler2D palms0;    // near (premultiplied)
layout(binding = 4) uniform sampler2D palms1;    // far
layout(binding = 5) uniform sampler2D cover;     // R near palms, G far palms, B open sky
layout(binding = 6) uniform sampler2D grain;     // tileable soft noise: G coarse, B fine

float h(float a, float b) { return fract(sin(a * 12.9898 + b * 20.1318) * 43758.5453); }
vec3 light(vec3 c) { return c * c * c * 4.0; }
// one wind for everything, 0 to about 1: a stiff breeze with gusts
float wind(float t) { float g = 0.5 + 0.5 * sin(0.43 * t + 1.7 * sin(0.17 * t)); return 0.42 + 0.40 * g * g + 0.13 * sin(1.9 * t + 1.3) + 0.06 * sin(3.7 * t + 0.4); }

// rings from drops on the road: how far they push the reflection. p in cells, one drop each, again and again
vec2 rings(vec2 p, float seed) {
    vec2 c = floor(p), f = fract(p) - 0.5; float r = h(c.x + seed, c.y), t = time * (0.7 + 0.5 * r) + r * 17.0, k = floor(t); t -= k;
    vec2 o = f - (vec2(h(c.x + k, c.y + seed), h(c.y + seed, c.x - k)) - 0.5) * 0.3; float d = length(o), x = (d - 0.34 * t) * 26.0;
    return o / max(d, 0.02) * sin(x * 1.6) * exp(-x * x * 0.35) * (1.0 - t) * smoothstep(0.0, 0.08, t);
}
// one sheet of falling drops: n columns over the picture's height, each with a drop of its own per cell
float rain(vec2 p, float n, float tall, float speed, float seed) {
    p.x *= n; float c = floor(p.x), r = fract((c + seed) * 0.7548777); r = fract(r * (r + 23.17) * 7.31);
    p.y = p.y * tall - time * speed * (0.85 + 0.3 * r) - r * 31.0;
    float k = floor(p.y), y = p.y - k, q = fract((k + r * 57.0) * 0.5698403); q = fract(q * (q + 31.7) * 5.13);
    if (q < 0.45) return 0.0;
    float x = fract(p.x) - 0.2 - 0.6 * fract(q * 41.3), e = max(1.0 - 30.0 * x * x, 0.0); return e * e * e * smoothstep(0.0, 0.75, y) * smoothstep(1.0, 0.92, y);
}

// how bright the signs of kind i are now: mostly steady, now and then a stutter
float lit(float i) {
    float slot = 7.0 + 6.0 * h(i, 1.7), k = floor(time / slot), x = time - k * slot;
    float hum = 0.97 + 0.03 * sin(time * 31.0 + i * 9.0);
    if (h(i, k + 0.37) < 0.5) return hum;                    // quiet this time
    float start = slot * (0.1 + 0.6 * h(i + 0.5, k)), dur = 0.25 + 0.9 * h(i + 0.8, k);
    if (x < start || x > start + dur) return hum;
    return h(i + k, floor((x - start) * 12.0)) < 0.5 ? 0.10 : hum;
}

void main() {
    // cover the window, cropping the picture's sides (or top and bottom) as needed
    vec2 uv = qt_TexCoord0; const float pa = 16.0 / 9.0;
    if (aspect < pa) uv.x = 0.5 + (uv.x - 0.5) * aspect / pa; else { float k = pa / aspect, a = 0.1 + 1.2 * max(0.75 - k, 0.0); uv.y = a + (uv.y - a) * k; }   // (a wide window keeps the moon)
    float cx = uv.x - 0.5, below = uv.y - 0.6;               // the horizon lies at 0.6
    float gust = wind(time);
    // the water on the road: ripples run over it with the wind, and drops ring in it
    vec2 q = uv; float glint = 0.0;
    float road = smoothstep(0.004, 0.03, below) * smoothstep(0.0, 0.05, 2.25 * below - abs(cx) + 0.06);
    if (road > 0.0) {
        float z = 0.9 / max(below, 0.004); vec2 g = vec2(cx * z * 1.55, z);         // metres
        vec2 w = texture(grain, g * vec2(0.11, 0.06) + vec2(time * 0.05, time * 0.021)).gb + texture(grain, g * vec2(0.27, 0.13) - vec2(time * 0.07, -time * 0.03)).bg - 0.95;
        q += road * below * w * vec2(0.020, 0.030) * (0.5 + gust);
        float near = road * smoothstep(0.03, 0.12, below);
        if (near > 0.0) { vec2 d = rings(g * 1.9, 3.0) + rings(g * 2.7 + 0.37, 11.0); q += near * below * d * vec2(0.016, 0.028); glint = near * max(d.x * 0.5 - d.y, 0.0); }
    }
    vec3 col = light(texture(street, q).rgb);
    vec3 s = light(texture(signs, q).rgb);
    float right = smoothstep(0.42, 0.58, uv.x);              // the two sides of the street keep their own time
    s *= vec3(mix(lit(1.0), lit(2.0), right), mix(lit(3.0), lit(4.0), right), mix(lit(5.0), lit(6.0), right));
    col += vec3(1.0, 0.13, 0.50) * s.r + vec3(0.08, 0.80, 1.0) * s.g + vec3(1.0, 0.52, 0.10) * s.b;

    col *= 1.0 + 0.9 * glint; col += vec3(0.05, 0.05, 0.08) * glint;

    float open = texture(cover, uv).b;
    if (open > 0.02) {
        // clouds on a ceiling above the street, torn by the wind
        float up = max(0.6 - uv.y, 0.0), z = 1.0 / (up + 0.16); vec2 g = vec2(cx * pa * z, z) * 0.16 + vec2(-time * 0.0075, time * 0.0012);
        float n = texture(grain, g * vec2(0.8, 1.0)).g * 0.62 + texture(grain, g * vec2(1.7, 2.3) + vec2(-time * 0.004, 0.31)).b * 0.38;
        n += (texture(grain, g * 5.3 + n * 0.25).b - 0.48) * 0.20;
        float cloud = smoothstep(0.36, 0.56, n), thick = smoothstep(0.44, 0.70, n);
        vec2 m = vec2((uv.x - 0.56) * pa, uv.y - 0.090); float d = length(m), aa = fwidth(d);
        vec3 sky = mix(vec3(0.012, 0.014, 0.040), vec3(0.055, 0.030, 0.085), exp(-up * 3.2));
        float glow = exp(-d * 9.0) + 0.35 * exp(-d * 3.2);
        // the clouds: dark bellies, lit violet by the town below and silver by the moon where they are thin
        vec3 c = vec3(0.040, 0.026, 0.066) * (0.5 + 1.3 * n) + vec3(0.22, 0.065, 0.20) * exp(-up * 6.5) * (0.4 + n);
        c += vec3(0.62, 0.70, 0.95) * glow * (0.75 * (1.0 - thick) + 0.10);
        sky = mix(sky + vec3(0.50, 0.60, 0.95) * glow * 0.32, c, cloud);
        // the moon, round and sharp, with its dark plains; thin cloud passes over it
        float disc = 1.0 - smoothstep(0.069 - aa, 0.069 + aa, d);
        if (disc > 0.0) {
            vec2 p = m / 0.069; float plains = texture(grain, p * 0.16 + vec2(0.13, 0.62)).g * 0.7 + texture(grain, p * 0.34 + vec2(0.40, 0.17)).b * 0.3;
            float pits = texture(grain, p * 0.9 + 0.2).b;
            vec3 moon = vec3(0.93, 0.96, 1.0) * (1.75 - 1.15 * smoothstep(0.38, 0.62, plains) + 0.5 * (pits - 0.5)) * (0.62 + 0.38 * sqrt(max(1.0 - dot(p, p), 0.0)));
            sky = mix(sky, moon * mix(1.0, 0.34, thick) + c * cloud * 0.4, disc);
        }
        col = mix(col, sky + col, open);
    }
    // rain in the air at the end of the street, in drifting veils
    float hz = exp(-abs(below + 0.03) * 13.0) * exp(-abs(cx) * 5.0);
    col += vec3(0.26, 0.10, 0.30) * hz * (0.35 + 0.9 * texture(grain, vec2(uv.x * 0.9 - time * 0.03, uv.y * 0.35 + time * 0.012)).g);

    // the far palms: how far away they stand follows from where they are in the picture; then the two near ones
    float z = clamp(2.717 / max(abs(cx), 0.02), 12.0, 110.0);
    float up = clamp((0.6 + 0.891 / z - uv.y) * z / 5.3, 0.0, 1.4);      // 0 at the foot, 1 at the crown
    vec2 p = uv + vec2(-0.095 / z * up * up * (2.6 * wind(time - z * 0.05) - 1.2), 0.0)
           + vec2(0.006, 0.013) / z * up * up * (0.4 + gust) * sin(vec2(7.3, 5.9) * time + uv.x * vec2(210.0, 160.0) + uv.y * vec2(90.0, 120.0));
    float a = texture(cover, p).g; if (a > 0.02) col = col * (1.0 - a) + light(texture(palms1, p).rgb);
    up = clamp((0.733 - uv.y) / 1.05, 0.0, 1.2);
    p = uv + vec2(-0.020 * up * up * (2.4 * wind(time + (cx > 0.0 ? 0.5 : 0.0)) - 1.1), 0.0)
      + vec2(0.0008, 0.0020) * up * up * (0.4 + gust) * sin(vec2(6.1, 4.7) * time + uv.x * vec2(62.0, 46.0) + uv.y * vec2(25.0, 40.0));
    a = texture(cover, p).r; if (a > 0.02) col = col * (1.0 - a) + light(texture(palms0, p).rgb);

    // the rain: three sheets, slanting with the wind, lit by what is behind them
    vec2 r = vec2(uv.x * pa + (uv.y - 0.5) * (0.10 + 0.20 * gust), uv.y);
    float drops = rain(r, 34.0, 1.9, 4.6, 2.0) * 0.55 + rain(r + 0.21, 74.0, 3.4, 6.2, 5.0) * 0.42 + rain(r + 0.57, 150.0, 6.5, 8.5, 9.0) * 0.30;
    col += drops * (col * 0.55 + vec3(0.085, 0.075, 0.115));

    // calmer behind the interface, darker towards the corners
    vec2 v = uv - 0.5;
    col *= 1.0 - 0.42 * smoothstep(0.42, 0.20, abs(cx)) * smoothstep(0.42, 0.62, uv.y);
    col *= (1.0 - 0.55 * dot(v, v)) * 0.62;
    col = col * (2.51 * col + 0.03) / (col * (2.43 * col + 0.59) + 0.14);      // film curve
    col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2)) + (h(gl_FragCoord.x, gl_FragCoord.y) - 0.5) / 255.0;
    fragColor = vec4(max(col, 0.0), 1.0) * qt_Opacity;
}
