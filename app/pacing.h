// Which picture belongs on the screen at each of its refreshes, for a game that draws `rate` frames a second. The screen
// is one real frame behind the game, so that there is always a frame on either side.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace vey {

// the frame rates that lie evenly on the screen: the game's own, its multiples that divide the refresh rate, and the
// refresh rate itself (40 fps on 60 Hz: every refresh gets a picture of its own moment)
inline std::vector<int> outputRates(int rate, int refresh) {
    std::vector<int> out{ rate };
    for (int r = 2 * rate; r <= refresh; r += rate) if (refresh % r == 0) out.push_back(r);
    if (out.back() < refresh) out.push_back(refresh);
    return out;
}
inline int outputRate(int wanted, int rate, int refresh) {      // the highest of them that is not above the one wanted
    int best = rate;
    for (const int r : outputRates(rate, refresh)) if (r <= wanted) best = std::max(best, r);
    return best;
}

struct Moment { int64_t newest; int part; float t; };           // between the real frames newest - 1 and newest; part 0: the real one
inline Moment moment(int64_t step, int rate, int refresh, int out) {
    const int64_t at = step * rate, left = at % refresh;
    if (out <= rate) return { at / refresh + 1, 0, 0.f };
    if (out == refresh) return { at / refresh + 1, int(left), float(left) / float(refresh) };
    const int m = out / rate, k = int(left * m / refresh);
    return { at / refresh + 1, k, float(k) / float(m) };
}

}  // namespace vey
