// The sound of a stream between the network and the speakers: how much of it waits. It begins with 20 ms in hand and keeps more when the network turns out to
// need it; what is too much is taken out where it cannot be heard, one piece laid softly over another. A packet that never came is the one before it, played
// backwards and dying away: so nothing here ever ends or begins at an edge.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace vey {
class Reserve {
public:
    static constexpr size_t kMs = 48, kLeast = 20 * kMs, kMost = 80 * kMs, kSoft = 5 * kMs;      // 48 kHz
    void clear(int channels) { of_ = size_t(channels); s_.clear(); at_ = 0; rolling_ = false; rise_ = true; lost_ = 0; want_ = kLeast; low_ = ~size_t(0); seen_ = calm_ = dry_ = 0; }
    size_t waits() const { return (s_.size() - at_) / of_; }
    size_t wants() const { return want_; }
    size_t dry() const { return dry_; }                // how often it ran out
    bool rolling() const { return rolling_; }
    // room for n more; they are to be written there, and then put
    int16_t *more(size_t n) {
        if (at_ > 250 * kMs * of_) { s_.erase(s_.begin(), s_.begin() + std::ptrdiff_t(at_)); at_ = 0; }
        const size_t end = s_.size(); s_.resize(end + n * of_, 0); return s_.data() + end;
    }
    void put(size_t n) {
        if (lost_) { fade(s_.size() - n * of_, std::min(n, kSoft / 2), true); lost_ = 0; }
        seen_ += n; low_ = std::min(low_, waits());
        if (waits() > want_ + 60 * kMs) { drop(waits() - want_ - 10 * kMs); low_ = ~size_t(0); seen_ = 0; }
        else if (seen_ >= 2000 * kMs) {                // two seconds: what has waited all the time is not needed
            if (low_ != ~size_t(0) && low_ > want_ + 10 * kMs) drop(low_ - want_);
            low_ = ~size_t(0); seen_ = 0; calm_ += 2; if (calm_ >= 60 && want_ > kLeast) { want_ -= 10 * kMs; calm_ = 0; }
        }
    }
    void lose(size_t n) {
        const size_t have = waits(), back = std::min(have, n); int16_t *const to = more(n); if (lost_++ || !back) return;
        for (size_t i = 0; i < back; ++i) for (size_t c = 0; c < of_; ++c) to[i * of_ + c] = int16_t(int32_t(*(to - of_ * (i + 1) + c)) * int32_t(back - i) / int32_t(back));
    }
    // up to n of them, or none yet; then used
    const int16_t *next(size_t want, size_t &n) {
        n = 0; const size_t have = waits(); if (!rolling_ && have < std::max(want_, want)) return nullptr;
        n = std::min(have, want); if (!n) { stop(); return nullptr; }
        if (rise_) { fade(at_, std::min(n, kSoft / 2), true); rise_ = false; }
        if (n < want) { fade(at_, n, false); stop(); } else rolling_ = true;
        const int16_t *const from = s_.data() + at_; at_ += n * of_; return from;
    }
private:
    void stop() { rolling_ = false; rise_ = true; ++dry_; calm_ = 0; low_ = ~size_t(0); seen_ = 0; want_ = std::min(kMost, want_ + 10 * kMs); }
    void fade(size_t at, size_t n, bool in) { for (size_t i = 0; i < n; ++i) for (size_t c = 0; c < of_; ++c) { int16_t &x = s_[at + i * of_ + c]; x = int16_t(int32_t(x) * int32_t(in ? i : n - i) / int32_t(n)); } }
    void drop(size_t n) {                              // from what comes next, which goes over into what comes n later
        const size_t over = std::min(kSoft, waits() - n); int16_t *const a = s_.data() + at_, *const b = a + n * of_;
        for (size_t i = 0; i < over; ++i) for (size_t c = 0; c < of_; ++c) b[i * of_ + c] = int16_t((int32_t(a[i * of_ + c]) * int32_t(over - i) + int32_t(b[i * of_ + c]) * int32_t(i)) / int32_t(over));
        at_ += n * of_;
    }
    std::vector<int16_t> s_; size_t of_ = 2, at_ = 0, want_ = kLeast, low_ = ~size_t(0), seen_ = 0, calm_ = 0, dry_ = 0, lost_ = 0; bool rolling_ = false, rise_ = true;
};
}  // namespace vey
