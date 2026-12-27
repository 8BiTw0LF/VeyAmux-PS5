// Virtual surround: eight channels to two ears, as if the speakers of a 7.1 set stood around whoever wears the headphones.
#pragma once
#include <cstdint>

namespace vey {

class Head {
public:
    // eight channels in FFmpeg's order (front left, right, middle, low, back left, right, side left, right), added to `out` (stereo)
    void add(const int16_t *in, int count, int16_t *out);
    void clear();
private:
    static constexpr int kLong = 224, kKept = 1024;    // (a power of two)
    float past_[7][kKept * 2] = {}, low_[2] = {}, gain_ = 1; int at_ = 0;       // each sample twice, so that the last kLong always lie in a row
};

}  // namespace vey
