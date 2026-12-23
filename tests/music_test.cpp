// The styles' change and loop, on a PC: tests/run.sh
#include "music.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
int main(int, char **argv) {
    const std::string d = argv[1]; const std::string f[4] = { d + "/nexus3.ogg", d + "/nexus3-code.ogg", d + "/nexus3-inferno.ogg", d + "/nexus3-retro.ogg" };
    vey::Music m, one; if (!m.load(f) || !one.load(f)) { std::puts("FAIL load"); return 1; }
    m.setVolume(1); one.setVolume(1); one.setStyle(2); std::vector<int16_t> a(512), b(512); int64_t n = 0; int bad = 0;
    auto go = [&](int blocks) { for (int i = 0; i < blocks; ++i) { m.fill(a.data(), 256); one.fill(b.data(), 256); n += 256; } };
    const auto check = [&](bool ok, const char *w) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", w); bad += !ok; };
    go(2000); m.setStyle(1); go(400); check(m.position() == n, "a change goes on from the same sample"); m.setStyle(2); go(400);
    double e = 0, s = 1; for (int i = 0; i < 512; ++i) { e += std::pow(a[size_t(i)] - b[size_t(i)], 2); s += std::pow(b[size_t(i)], 2); } check(m.position() == n && std::sqrt(e / s) < 0.05, "and is then exactly the new style");
    go(int((368 * 48000 - n) / 256)); m.setStyle(3); go(600); check(m.position() == one.position() && m.position() < 48000 * 4, "the loop, with a change across it");
    m.setPlaying(false); go(200); int peak = 0; for (int16_t v : a) peak = std::max(peak, std::abs(int(v))); check(peak == 0, "a pause is silent");
    return bad != 0;
}
