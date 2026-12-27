#include "head.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace vey {

namespace {
#include "head.inc"
typedef float Eight __attribute__((vector_size(32), aligned(4), may_alias));
float reach(const float *newest, const float *ear) {   // (the samples lie from the newest to the oldest)
    Eight sum{}; for (int i = 0; i < 224; i += 8) sum += *reinterpret_cast<const Eight *>(newest + i) * *reinterpret_cast<const Eight *>(ear + i);
    float s = 0; for (int i = 0; i < 8; ++i) s += sum[i];
    return s;
}
}  // namespace

void Head::clear() { std::memset(past_, 0, sizeof(past_)); low_[0] = low_[1] = 0; gain_ = 1; at_ = 0; }
void Head::add(const int16_t *in, int count, int16_t *out) {
    static const int from[7] = { 0, 1, 2, 4, 5, 6, 7 }; static const float *const same[4] = { frontNear, middleNear, backNear, sideNear }, *const other[4] = { frontFar, middleFar, backFar, sideFar };
    for (int i = 0; i < count; ++i) {
        at_ = (at_ - 1) & (kKept - 1); float ears[2] = {};
        for (int c = 0; c < 7; ++c) past_[c][at_] = past_[c][at_ + kKept] = float(in[i * 8 + from[c]]);
        const auto speaker = [&](int c, int where, bool right) { const float *n = &past_[c][at_]; ears[right] += reach(n, same[where]); ears[!right] += reach(n, other[where]); };
        speaker(0, 0, false); speaker(1, 0, true); speaker(3, 2, false); speaker(4, 2, true); speaker(5, 3, false); speaker(6, 3, true); { const float m = reach(&past_[2][at_], same[1]); ears[0] += m; ears[1] += m; }
        // the low channel has no direction; only its depths, below 120 Hz or so
        low_[0] += (float(in[i * 8 + 3]) - low_[0]) * .0156f; low_[1] += (low_[0] - low_[1]) * .0156f; for (float &e : ears) e = (e * .5f + low_[1]) * gain_;
        const float most = std::max(std::fabs(ears[0]), std::fabs(ears[1])); if (most > 31000) { const float less = 31000 / most; gain_ *= less; for (float &e : ears) e *= less; } else gain_ += (1 - gain_) * .00004f;      // (louder than there is room for: turned down at once, up again within a second)
        for (int k = 0; k < 2; ++k) out[i * 2 + k] = int16_t(std::clamp(int(out[i * 2 + k]) + int(ears[k]), -32768, 32767));
    }
}

void speakers(const int16_t *from, int count, int of, int16_t *to, int channels, Head *head) {
    const auto add = [](int16_t &x, float v) { x = int16_t(std::clamp(int(x) + int(v), -32768, 32767)); };
    if (of == 2) { for (int i = 0; i < count; ++i) for (int c = 0; c < 2; ++c) add(to[i * channels + c], from[i * 2 + c]); }
    else if (channels == 8) { static const int place[8] = { 0, 1, 2, 3, 6, 7, 4, 5 }; for (int i = 0; i < count; ++i) for (int c = 0; c < 8; ++c) add(to[i * 8 + c], from[i * 8 + place[c]]); }
    else if (head) head->add(from, count, to);
    else for (int i = 0; i < count; ++i) for (int c = 0; c < 2; ++c) { const int16_t *s = from + i * 8; add(to[i * 2 + c], .3204f * (s[c] + .7071f * (float(s[2]) + s[4 + c] + s[6 + c]))); }        // (so that all of them at their loudest just fit)
}

}  // namespace vey
