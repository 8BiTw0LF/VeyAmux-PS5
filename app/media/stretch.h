// Sound at another speed without another pitch: pieces of 30 ms are laid over each other where they fit best (WSOLA).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vey {

class Stretch {
public:
    void clear() { tail_.clear(); out_.clear(); outAt_ = 0; part_ = 0; }
    // `count` frames of `of` channels to `to`, out of the `have` at `in`; how many of those are done with. Too few: the rest of `to` is left alone, `made` says how many came
    size_t pull(const int16_t *in, size_t have, size_t of, double speed, int16_t *to, size_t count, size_t &made) {
        size_t used = 0; if (of != of_) { clear(); of_ = of; }
        while ((out_.size() - outAt_) / of < count) {
            if (have - used < kSearch + kHop + kOver) break;
            const int16_t *const at = in + used * of; size_t best = 0;
            if (!tail_.empty()) {
                double most = -1e300; for (size_t d = 0; d < kSearch; d += 4) { const double m = match(at + d * of); if (m > most) { most = m; best = d; } }
                for (size_t d = best > 3 ? best - 3 : 0, end = std::min(best + 4, kSearch); d < end; ++d) { const double m = match(at + d * of); if (m > most) { most = m; best = d; } }
            }
            const int16_t *const from = at + best * of; if (outAt_ > 1 << 16) { out_.erase(out_.begin(), out_.begin() + std::ptrdiff_t(outAt_)); outAt_ = 0; }
            for (size_t i = 0; i < kOver * of; ++i) { const float k = tail_.empty() ? 1.f : (float(i / of) + .5f) / float(kOver); out_.push_back(int16_t(std::lround(float(from[i]) * k + (tail_.empty() ? 0.f : float(tail_[i]) * (1 - k))))); }
            out_.insert(out_.end(), from + kOver * of, from + kHop * of); tail_.assign(from + kHop * of, from + (kHop + kOver) * of);
            part_ += double(kHop) * speed; const size_t step = size_t(part_); part_ -= double(step); used += std::min(step, have - used);
        }
        made = std::min(count, (out_.size() - outAt_) / of); std::copy_n(out_.begin() + std::ptrdiff_t(outAt_), made * of, to); outAt_ += made * of; return used;
    }

private:
    static constexpr size_t kHop = 1440, kOver = 480, kSearch = 600;
    double match(const int16_t *x) const {             // how alike it is to what would have come (the first two channels)
        double same = 0, own = 1; for (size_t i = 0; i < kOver; i += 3) { const double a = tail_[i * of_] + tail_[i * of_ + 1], b = x[i * of_] + x[i * of_ + 1]; same += a * b; own += b * b; }
        return same / std::sqrt(own);
    }
    std::vector<int16_t> tail_, out_; size_t outAt_ = 0, of_ = 2; double part_ = 0;
};

}  // namespace vey
