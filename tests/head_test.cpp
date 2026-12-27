// Virtual surround: what comes from the left reaches the left ear first and loudest, nothing distorts, and it is quick enough.
#include "../app/media/head.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
static int wrong = 0;
static void check(bool ok, const char *what, double got = 0) { std::printf("%s %s (%.2f)\n", ok ? "ok  " : "FAIL", what, got); wrong += !ok; }
int main() {
    const auto play = [](int channel, float hz, float loud, int n = 9600) { vey::Head h; std::vector<int16_t> in(size_t(n) * 8), out(size_t(n) * 2); for (int i = 0; i < n; ++i) for (int c = 0; c < 8; ++c) if (c == channel || channel == 8) in[size_t(i * 8 + c)] = int16_t(loud * 32767 * std::sin(i * 2 * M_PI * hz / 48000)); h.add(in.data(), n, out.data()); return out; };
    const auto level = [](const std::vector<int16_t> &o, int ear) { double s = 0; for (size_t i = o.size() / 4; i < o.size() / 2; ++i) s += double(o[i * 2 + size_t(ear)]) * o[i * 2 + size_t(ear)]; return 10 * std::log10(s / double(o.size() / 4) + 1e-9); };
    const auto first = [](int channel, int ear) { vey::Head h; int16_t in[8 * 400] = {}, out[800] = {}; in[channel] = 30000; h.add(in, 400, out); int most = 0; for (int i = 0; i < 400; ++i) most = std::max(most, std::abs(int(out[i * 2 + ear]))); for (int i = 0; i < 400; ++i) if (std::abs(int(out[i * 2 + ear])) > most / 3) return i; return 999; };
    for (const int c : { 0, 4, 6 }) { const auto l = play(c, 3000, .3f), r = play(c + 1, 3000, .3f); check(level(l, 0) > level(l, 1) + 3 && std::fabs(level(l, 0) - level(r, 1)) < .1 && std::fabs(level(l, 1) - level(r, 0)) < .1, "a speaker at the left is loudest in the left ear, and the right one the same way round", level(l, 0) - level(l, 1)); check(first(c, 0) < first(c, 1) && first(c, 1) - first(c, 0) < 50, "and heard there first (48 = 1 ms)", first(c, 1) - first(c, 0)); }
    check(std::fabs(level(play(2, 1000, .3f), 0) - level(play(2, 1000, .3f), 1)) < .01, "the middle is in the middle"); check(level(play(3, 50, .3f), 0) > level(play(3, 2000, .3f), 0) + 30, "the low channel gives only what is low");
    { const auto o = play(8, 440, 1); int most = 0, flat = 0; for (size_t i = 0; i < o.size(); ++i) { most = std::max(most, std::abs(int(o[i]))); flat += std::abs(int(o[i])) >= 32767; } check(most > 20000 && !flat, "everything at its loudest is not cut off", most); }
    { vey::Head h; std::vector<int16_t> in(256 * 8, 1000), out(512); const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 1000; ++i) { std::fill(out.begin(), out.end(), int16_t(0)); h.add(in.data(), 256, out.data()); } const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count() / 1000; check(ms < 2.5, "ms for 5.3 ms of sound", ms); }
    std::printf("%s\n", wrong ? "FAILED" : "all right"); return wrong != 0;
}
