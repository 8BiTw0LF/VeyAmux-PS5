// The last minutes of a retro game, to go back in: a state every other picture. Only the newest lies here whole; of each before it, what it had that was another,
// so that a minute of a Super Nintendo game takes a few MiB.
#pragma once
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

namespace vey {
class Rewind {
public:
    static constexpr size_t kState = 2u << 20, kRoom = 64u << 20, kSteps = 60 * 60;      // a state larger than this is not kept; all of them together; at 60 pictures a second, two minutes
    void clear() { newest_.clear(); steps_.clear(); held_ = 0; }
    size_t steps() const { return steps_.size(); }
    size_t held() const { return held_; }
    bool any() const { return !newest_.empty(); }
    void keep(const std::vector<uint8_t> &state) {
        if (state.empty() || state.size() > kState) { clear(); return; }
        const size_t words = (state.size() + 7) / 8; next_.assign(words, 0); std::memcpy(next_.data(), state.data(), state.size());
        if (size_ != state.size() || newest_.size() != words) { clear(); size_ = state.size(); newest_ = next_; return; }
        // runs of what stayed (their length), then of what did not (their length, and both states' words, one laid over the other)
        std::vector<uint64_t> d; for (size_t i = 0; i < words;) {
            const size_t a = i; while (i < words && next_[i] == newest_[i]) ++i;
            const size_t b = i; while (i < words && next_[i] != newest_[i]) ++i;
            d.push_back(uint64_t(b - a) << 32 | (i - b)); for (size_t k = b; k < i; ++k) d.push_back(next_[k] ^ newest_[k]);
        }
        newest_.swap(next_); d.shrink_to_fit(); held_ += d.size() * 8; steps_.push_back(std::move(d));
        while (steps_.size() > kSteps || held_ > kRoom) { held_ -= steps_.front().size() * 8; steps_.pop_front(); }
    }
    // the newest, and the one before it is the newest from then on; the oldest stays
    bool back(std::vector<uint8_t> &out) {
        if (newest_.empty()) return false;
        out.resize(size_); std::memcpy(out.data(), newest_.data(), size_); if (steps_.empty()) return true;
        const std::vector<uint64_t> &d = steps_.back(); size_t at = 0; for (size_t i = 0; i < d.size();) { at += d[i] >> 32; for (size_t n = d[i++] & 0xffffffffu; n; --n) newest_[at++] ^= d[i++]; }
        held_ -= d.size() * 8; steps_.pop_back(); return true;
    }
private:
    std::vector<uint64_t> newest_, next_; std::deque<std::vector<uint64_t>> steps_; size_t size_ = 0, held_ = 0;
};
}  // namespace vey
