// Scene cuts in retro games: found when the picture is another one, not when it scrolls, shakes, fades or flashes a sprite.
#include "cut.h"
#include <cmath>
#include <cstdio>
#include <functional>
using namespace vey;
int main() {
    int bad = 0; const int w = 256, h = 224;
    using Rgb = std::function<void(int, int, int *)>;
    const auto paint = [&](const Rgb &f) { std::vector<uint8_t> p(size_t(w) * h * 4, 255); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { int c[3]; f(x, y, c); for (int i = 0; i < 3; ++i) p[4 * size_t(y * w + x) + size_t(i)] = uint8_t(std::clamp(c[i], 0, 255)); } return p; };
    // a field: sky, hills, brick ground, scrolled by s; a cave; a menu
    const auto field = [](int s, float light = 1) { return Rgb([=](int x, int y, int *c) { x += s; const int hill = 120 + int(24 * std::sin(x * 0.05)); const bool line = (y % 16 == 0) || ((x + (y / 16 % 2) * 8) % 16 == 0);
        const int a[3][3] = { { 92, 148, 252 }, { 0, 168, 0 }, { line ? 40 : 200, line ? 20 : 76, 12 } }; const int *k = a[y > 176 ? 2 : y > hill ? 1 : 0]; for (int i = 0; i < 3; ++i) c[i] = int(float(k[i]) * light); }); };
    const Rgb cave = [](int x, int y, int *c) { const bool b = ((x / 16 + y / 16) % 3) == 0; c[0] = b ? 60 : 8; c[1] = b ? 48 : 8; c[2] = b ? 88 : 16; };
    const Rgb menu = [](int x, int y, int *c) { const bool t = y % 32 < 10 && x > 60 && x < 190 && (x / 4) % 2; c[0] = c[1] = t ? 255 : 0; c[2] = t ? 255 : 120; };
    const auto run = [&](const char *what, const Rgb &a, const Rgb &b, bool want) { Cut cut; cut.see(paint(a).data(), w, h); if (cut.see(paint(b).data(), w, h) != want) { std::printf("FAIL %s: %s\n", what, want ? "a cut that was not seen" : "seen as a cut"); ++bad; } };
    run("standing still", field(0), field(0), false);
    for (int s : { 1, 4, 8, 16, 32 }) run("scrolling", field(0), field(s), false);
    for (float l = 1; l > 0.1f; l -= 0.125f) run("a fade", field(0, l), field(0, l - 0.125f), false);
    for (float l : { 0.3f, 0.5f, 1.6f }) { run("a flash", field(0), field(0, l), false); run("the end of a flash", field(0, l), field(4), false); }
    run("a large sprite", field(0), [&](int x, int y, int *c) { field(0)(x, y, c); if (x > 90 && x < 170 && y > 60 && y < 160) { c[0] = 250; c[1] = 250; c[2] = 40; } }, false);
    run("field to cave", field(0), cave, true); run("cave to field", cave, field(0), true);
    run("field to menu", field(0), menu, true); run("menu to field", menu, field(40), true);
    Cut c; if (!c.see(paint(cave).data(), w, h)) { std::puts("FAIL the first picture has none before it"); ++bad; }
    if (!bad) std::puts("ok   scene cuts are found; scrolling, fades and sprites are not taken for one");
    return bad != 0;
}
