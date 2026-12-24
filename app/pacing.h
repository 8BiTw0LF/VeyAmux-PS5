// Which picture belongs on the screen at each of its refreshes, for a game that draws `rate` frames a second.
// A generated frame needs the real one after it. So it is made the moment that one is there and shown at once, and the real
// frame follows as the last of its group: at 2x the picture is half a frame behind the game, not a whole one. (The idea has
// a name since LPZ Framegen 2.0: XRS Sync. The retro games here always did it.)
#pragma once
#include <algorithm>
#include <cstdint>
#include <numeric>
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

// newest: the game's latest frame. part 0: that frame itself, else the picture at t between newest - 1 and newest
struct Moment { int64_t newest; int part; float t; };
// how many equal steps a real frame is shown in
inline int steps(int rate, int refresh, int out) { return out <= rate ? 1 : out == refresh ? refresh / std::gcd(rate, refresh) : out / rate; }
inline Moment moment(int64_t step, int rate, int refresh, int out) {
    const int64_t at = step * rate, left = at % refresh;
    const int m = steps(rate, refresh, out), part = int(left * m / refresh) + 1;
    return { at / refresh + 1, part == m ? 0 : part, part == m ? 1.f : float(part) / float(m) };
}

}  // namespace vey
