#version 440
// The Retro theme's start screen: the top of a games console seen close, rendered once (tools/backgrounds). Two lights are
// kept apart in their own picture and live here: R the power light, which glows up and down slowly, and G the light of a
// television in the room, which changes as pictures do.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf { mat4 qt_Matrix; float qt_Opacity; float time; float aspect; };
layout(binding = 1) uniform sampler2D plate;
layout(binding = 2) uniform sampler2D light;

float h1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
float h2(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
// the television: a new scene every second or two, with a short change between them
vec3 scene(float k) { return mix(vec3(0.35, 0.60, 1.0), vec3(h1(k + 1.0), h1(k + 2.0), h1(k + 3.0)), 0.45) * (0.35 + 0.65 * h1(k * 1.3)); }

void main() {
    vec2 uv = qt_TexCoord0; const float pa = 16.0 / 9.0;
    if (aspect < pa) uv.x = 0.5 + (uv.x - 0.5) * aspect / pa; else uv.y = 0.12 + (uv.y - 0.12) * pa / aspect;   // (a wide window: the slots stay clear of the name at the top)
    vec3 c = texture(plate, uv).rgb; c *= c;                    // (about linear light)
    vec2 l = texture(light, uv).rg; l *= l;
    float t = time * 0.7, k = floor(t); vec3 tv = mix(scene(k), scene(k + 1.0), smoothstep(0.86, 1.0, t - k));
    float led = 0.55 + 0.45 * sin(time * 1.1); led = 0.18 + 0.82 * led * led;
    // a cloud passing the window now and then
    float cloud = 0.95 + 0.05 * sin(time * 0.16 + uv.x * 2.2 - uv.y);
    c = c * cloud * 0.88 + c * l.g * tv * 0.30 + vec3(1.0, 0.07, 0.035) * l.r * led * 1.6;
    vec2 v = uv - 0.5; c *= 1.0 - 0.40 * dot(v, v);
    c = sqrt(c) + (h2(gl_FragCoord.xy) - 0.5) / 255.0;
    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0) * qt_Opacity;
}
