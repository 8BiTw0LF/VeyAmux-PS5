// Has the game cut to another scene (a new room, a menu, a loaded state)? Two pictures with nothing in common have no
// picture between them: what frame generation makes of them is a mix of both.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace vey {

class Cut {
    // all must hold, as each alone has an innocent cause: a scrolling or shaking picture changes most pixels but not which
    // colours each part of it has; a fade or a flash changes the colours, but the same things are still in the same places
    static constexpr int kGrid = 64, kParts = 3, kColours = 64;
    static constexpr float kPixels = 20.f, kMix = 0.45f, kAlike = 0.7f;   // mean change per channel (of 255); share of colours exchanged; correlation
    std::vector<uint8_t> before_;
    int colours_[kParts * kParts][kColours] = {}, w_ = 0, h_ = 0;
    static float correlation(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {   // of the brightness
        const auto grey = [](const uint8_t *p) { return 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2]; };
        double ma = 0, mb = 0, ab = 0, aa = 0, bb = 0; const double n = double(a.size() / 3);
        for (size_t i = 0; i < a.size(); i += 3) { ma += grey(&a[i]) / n; mb += grey(&b[i]) / n; }
        for (size_t i = 0; i < a.size(); i += 3) { const double x = grey(&a[i]) - ma, y = grey(&b[i]) - mb; ab += x * y; aa += x * x; bb += y * y; }
        return aa * bb > 0 ? float(ab / std::sqrt(aa * bb)) : 0.f;
    }
public:
    bool see(const uint8_t *rgba, int w, int h) {               // tightly packed; true: unlike the picture before (or the first)
        if (!rgba || w < 1 || h < 1) return true;
        std::vector<uint8_t> now(size_t(kGrid) * kGrid * 3);
        int colours[kParts * kParts][kColours] = {}, count[kParts * kParts] = {};
        long change = 0;
        const bool first = before_.empty() || w != w_ || h != h_;
        for (int y = 0; y < kGrid; ++y) for (int x = 0; x < kGrid; ++x) {
            const uint8_t *p = rgba + 4 * (size_t((2 * y + 1) * h / (2 * kGrid)) * size_t(w) + size_t((2 * x + 1) * w / (2 * kGrid)));
            uint8_t *q = &now[3 * size_t(y * kGrid + x)];
            std::memcpy(q, p, 3);
            const int part = y * kParts / kGrid * kParts + x * kParts / kGrid;
            ++colours[part][(p[0] >> 6) << 4 | (p[1] >> 6) << 2 | p[2] >> 6]; ++count[part];
            if (!first) for (int c = 0; c < 3; ++c) change += std::abs(int(q[c]) - int(before_[3 * size_t(y * kGrid + x) + size_t(c)]));
        }
        float mix = 0;
        for (int i = 0; i < kParts * kParts; ++i) { int d = 0; for (int c = 0; c < kColours; ++c) d += std::abs(colours[i][c] - colours_[i][c]); mix += float(d) / float(2 * count[i] * kParts * kParts); }
        const bool alike = !first && correlation(now, before_) > kAlike;
        before_.swap(now); std::memcpy(colours_, colours, sizeof(colours)); w_ = w; h_ = h;
        return first || (float(change) / float(kGrid * kGrid * 3) > kPixels && mix > kMix && !alike);
    }
};

}  // namespace vey
