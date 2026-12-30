// The enlarging of films and streams (shaders/glsl/veyamux/sgsr.glsl, read here as C++): closer to the large picture than the plain way, and never brighter or
// darker than what is around it. With a file of RGBA and its size: that picture, made half as large and enlarged again.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <glm/glm.hpp>
using namespace glm;
struct Map { int w, h; std::vector<vec4> p; const vec4 &at(int x, int y) const { return p[size_t(clamp(y, 0, h - 1) * w + clamp(x, 0, w - 1))]; } };
using sampler2D = const Map &;
static ivec2 textureSize(sampler2D m, int) { return { m.w, m.h }; }
static vec4 texelFetch(sampler2D m, ivec2 p, int) { return m.p[size_t(p.y * m.w + p.x)]; }
#include "sgsr.inc"
static vec3 plainly(const Map &m, vec2 uv) { const vec2 at = uv * vec2(m.w, m.h) - .5f, b = floor(at), f = at - b; const int x = int(b.x), y = int(b.y); return vec3(mix(mix(m.at(x, y), m.at(x + 1, y), f.x), mix(m.at(x, y + 1), m.at(x + 1, y + 1), f.x), f.y)); }
static double db(double e, size_t n) { return -10 * std::log10(e / double(n) + 1e-12); }
int main(int argc, char **argv) {
    Map big; if (argc > 3) { big.w = std::atoi(argv[2]); big.h = std::atoi(argv[3]); std::vector<unsigned char> b(size_t(big.w) * size_t(big.h) * 4); FILE *f = std::fopen(argv[1], "rb"); if (!f || std::fseek(f, long(b.size()) * (argc > 4 ? std::atol(argv[4]) : 0), SEEK_SET) || std::fread(b.data(), 1, b.size(), f) != b.size()) return 2; std::fclose(f); for (size_t i = 0; i < b.size(); i += 4) big.p.push_back(vec4(b[i], b[i + 1], b[i + 2], 255) / 255.f); }
    else { big.w = 640; big.h = 480; for (int y = 0; y < 480; ++y) for (int x = 0; x < 640; ++x) { const float a = float(x) - 320, b = float(y) - 240, r = std::sqrt(a * a + b * b), k = std::fmod(r, 46.f) < 23 || std::fabs(a * .4f - b) < 3 ? .85f : .15f; big.p.push_back(vec4(k, k * .9f, .3f + k * .4f, 1)); } }
    Map s; s.w = big.w / 2; s.h = big.h / 2; for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) s.p.push_back((big.at(2 * x, 2 * y) + big.at(2 * x + 1, 2 * y) + big.at(2 * x, 2 * y + 1) + big.at(2 * x + 1, 2 * y + 1)) * .25f);
    double e[2] = {}, sharp[3] = {}; int over = 0; std::vector<unsigned char> o; vec3 left[3] = {};
    for (int y = 0; y < s.h * 2; ++y) for (int x = 0; x < s.w * 2; ++x) {
        const vec2 uv = (vec2(x, y) + .5f) / vec2(s.w * 2, s.h * 2); const vec3 a = plainly(s, uv), b = enlarge(s, uv, a), t = vec3(big.at(x, y)); e[0] += dot(a - t, a - t) / 3; e[1] += dot(b - t, b - t) / 3; const vec3 now[3] = { a, b, t };
        for (int i = 0; i < 3; ++i) { if (x) sharp[i] += std::fabs(now[i].g - left[i].g); left[i] = now[i]; }
        const vec2 at = uv * vec2(s.w, s.h) - .5f; float low = 1, high = 0; for (int j = 0; j < 4; ++j) { const float v = s.at(int(std::floor(at.x)) + (j & 1), int(std::floor(at.y)) + j / 2).g; low = min(low, v); high = max(high, v); } over += b.g < low - 1e-4f || b.g > high + 1e-4f || std::isnan(b.g);
        if (argc > 5) for (const vec3 &v : { b, a }) for (int i = 0; i < 3; ++i) o.push_back((unsigned char)(v[i] * 255 + .5f));
    }
    const size_t n = size_t(s.w) * size_t(s.h) * 4; std::printf("%s %.2f dB, plainly %.2f; its edges %.0f %% as sharp as the large picture's, plainly %.0f %%; %d too bright or dark\n", db(e[1], n) > db(e[0], n) - .15 && sharp[1] > sharp[0] && !over ? "ok  " : "FAIL", db(e[1], n), db(e[0], n), 100 * sharp[1] / sharp[2], 100 * sharp[0] / sharp[2], over);
    if (argc > 5) { FILE *f = std::fopen(argv[5], "wb"); std::fprintf(f, "P6 %d %d 255\n", s.w * 4, s.h * 2); std::fclose(f); f = std::fopen(argv[5], "ab"); for (int y = 0; y < s.h * 2; ++y) for (int side = 0; side < 2; ++side) for (int x = 0; x < s.w * 2; ++x) std::fwrite(&o[(size_t(y) * size_t(s.w) * 2 + size_t(x)) * 6 + size_t(side) * 3], 1, 3, f); std::fclose(f); }
    return !(db(e[1], n) > db(e[0], n) - .15 && sharp[1] > sharp[0] && !over);
}
