// The sound of a stream (app/live/reserve.h): a tone through a network that stutters, loses packets and runs a little too fast. No edge is ever heard.
#include "../app/live/reserve.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
static int bad; static void check(bool ok, const char *what, double a = 0, double b = 0) { std::printf("%s %s (%.1f, %.1f)\n", ok ? "ok  " : "FAIL", what, a, b); bad += !ok; }
struct Out { double edge = 0, waits = 0; size_t dry = 0, want = 0, silent = 0; };
// stutter: how many ms a packet can be late; lose: one in so many; fast: how much more comes than is played
static Out play(int channels, double stutter, int lose, double fast, double seconds, double rough = 0) {
    vey::Reserve r; r.clear(channels); std::mt19937 dice(7); Out o; double phase = 0, heard = 0; int16_t last = 0; size_t sum = 0, count = 0; double due = 0;
    const double step = 6.283185307 * 220 / 48000;
    std::vector<double> at; for (double t = 0; t < seconds; t += .005 / fast) { const bool bump = rough > 0 && t < rough && std::fmod(t, 1.) > .5 && std::fmod(t, 1.) < .5 + stutter / 1000; due = std::max(due, bump ? std::floor(t) + .5 + stutter / 1000 : t + (rough > 0 ? 0 : stutter / 1000 * std::uniform_real_distribution<double>(0, 1)(dice))); at.push_back(due); }
    size_t i = 0;
    for (double t = 0; t < seconds; t += 256. / 48000) {
        for (; i < at.size() && at[i] <= t; ++i) {
            if (lose && i % size_t(lose) == size_t(lose) - 1) { r.lose(240); phase += step * 240; continue; }
            int16_t *const to = r.more(240); for (int k = 0; k < 240; ++k, phase += step) for (int c = 0; c < channels; ++c) to[k * channels + c] = int16_t(12000 * std::sin(phase + c)); r.put(240);
        }
        size_t n; const int16_t *const s = r.next(256, n); for (size_t k = 0; k < 256; ++k) { const int16_t v = k < n ? s[k * size_t(channels)] : int16_t(0); if (t > .2) { o.edge = std::max(o.edge, std::fabs(double(v) - last)); if (k >= n) ++o.silent; } last = v; }
        if (t > seconds / 2) { sum += r.waits(); ++count; } heard = t;
    }
    (void)heard; o.waits = double(sum) / double(count) / 48; o.dry = r.dry(); o.want = r.wants() / 48; return o;
}
int main() {
    const double tone = 12000 * 6.283185307 * 220 / 48000, most = tone * 2.6;      // (what a tone does by itself from one to the next, and a little for two that go over into each other)
    { const Out o = play(2, 0, 0, 1, 20); check(o.edge < tone * 1.1 && !o.dry && !o.silent && o.waits < 32, "a good network: the tone as it is, about 20 ms in hand", o.edge, o.waits); }
    { const Out o = play(8, 8, 0, 1, 30); check(o.edge < most && o.dry <= 2 && o.waits < 45, "one that varies by 8 ms, in 7.1", o.edge, o.waits); }
    { const Out o = play(2, 45, 0, 1, 60, 60); check(o.edge < most && o.dry >= 1 && o.dry <= 4 && o.want >= 30, "a stop of 45 ms every second: it keeps more in hand, and then it holds", double(o.dry), double(o.want)); }
    { const Out o = play(2, 45, 0, 1, 300, 20); check(o.edge < most && o.want < 40 && o.waits < 60, "and when that is over, it is soon as close as before", double(o.want), o.waits); }
    { const Out o = play(2, 0, 20, 1, 20); check(o.edge < most && !o.dry, "one packet in 20 is lost: no edge", o.edge, most); }
    { const Out o = play(2, 0, 0, 1.002, 200); check(o.edge < most && !o.dry && o.waits < 45, "a PC whose clock is a little fast: never far behind", o.edge, o.waits); }
    { const Out o = play(2, 0, 0, .999, 200); check(o.edge < most && o.dry < 14, "one whose clock is slow: it dies away and comes back softly", o.edge, double(o.dry)); }
    { const Out o = play(2, 300, 0, 1, 30, 10); check(o.edge < most && o.waits < 110, "a long stop, and then all of it at once", o.edge, o.waits); }
    return bad != 0;
}
