// The demo's pacing: every generated frame shows its own moment, evenly, at 60 and 120 Hz.
#include "pacing.h"
#include <cmath>
#include <cstdio>
#include <set>
using namespace vey;
int main() {
    int bad = 0;
    const auto check = [&](bool ok, const char *w, int a, int b, int c) { if (!ok) { std::printf("FAIL %s: %d fps to %d at %d Hz\n", w, a, b, c); ++bad; } };
    for (const int refresh : { 60, 120 }) for (const int rate : { 30, 40, 60 }) for (const int out : outputRates(rate, refresh)) {
        double last = -1; int held = 0, pictures = 0; std::set<int> holds;
        for (int64_t s = 0; s < refresh; ++s) {                 // one second
            const Moment m = moment(s, rate, refresh, out); const double now = (double(m.newest - 1) + double(m.t)) / rate;
            check(m.t >= 0 && m.t < 1 && (m.part == 0) == (m.t == 0), "a place between two frames", rate, out, refresh);
            if (now != last) { if (last >= 0) { holds.insert(held); if (out > rate) check(std::fabs(now - last - 1.0 / out) < 1e-6, "even steps", rate, out, refresh); } ++pictures; held = 0; }
            ++held; last = now;
        }
        check(pictures == out, "that many pictures a second", rate, out, refresh); if (out > rate) check(holds.size() <= 1, "each is held equally long", rate, out, refresh);
    }
    const auto is = [&](std::vector<int> a, std::vector<int> b, int r, int h) { check(a == b, "the choices", r, 0, h); };
    is(outputRates(30, 120), { 30, 60, 120 }, 30, 120); is(outputRates(40, 120), { 40, 120 }, 40, 120); is(outputRates(60, 120), { 60, 120 }, 60, 120);
    is(outputRates(30, 60), { 30, 60 }, 30, 60); is(outputRates(40, 60), { 40, 60 }, 40, 60); is(outputRates(60, 60), { 60 }, 60, 60);
    if (!bad) std::puts("ok   the demo's frames are even: 30, 40 and 60 fps on 60 and 120 Hz");
    return bad != 0;
}
