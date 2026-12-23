#include "music.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

namespace vey {

Music::~Music() { for (stb_vorbis *t : track_) if (t) stb_vorbis_close(t); }

bool Music::load(const std::string (&files)[kStyles]) {
    for (int i = 0; i < kStyles; ++i) {
        std::ifstream f(files[i], std::ios::binary);
        data_[i].assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        int error = 0;
        track_[i] = data_[i].empty() ? nullptr : stb_vorbis_open_memory(data_[i].data(), int(data_[i].size()), &error, nullptr);
        if (!track_[i]) continue;
        const stb_vorbis_info info = stb_vorbis_get_info(track_[i]);
        if (info.sample_rate != 48000 || info.channels != 2) { stb_vorbis_close(track_[i]); track_[i] = nullptr; continue; }
        const int64_t n = stb_vorbis_stream_length_in_samples(track_[i]);
        length_ = length_ ? std::min(length_, n) : n;    // (all end together)
    }
    return length_ > 0;
}

void Music::read(int style, float *out, int count) {
    stb_vorbis *t = track_[style];
    int done = 0, empty = 0;
    while (done < count) {
        const int room = int(std::min<int64_t>(count - done, length_ - at_[style]));
        const int n = room > 0 ? stb_vorbis_get_samples_float_interleaved(t, 2, out + done * 2, room * 2) : 0;
        if (n <= 0) {
            if (++empty > 1) { std::fill(out + done * 2, out + count * 2, 0.f); return; }
            stb_vorbis_seek_start(t); at_[style] = 0;
            continue;
        }
        empty = 0; done += n; at_[style] += n;
    }
}

void Music::fill(int16_t *frames, int count) {
    const float target = playing_ ? volume_.load() : 0.f;
    if (length_ == 0 || (target <= 0.f && gain_ <= 0.0001f)) { std::fill(frames, frames + count * 2, int16_t(0)); return; }
    int wanted = std::clamp(wanted_.load(), 0, kStyles - 1);
    if (!track_[wanted]) wanted = now_ >= 0 ? now_ : 0;
    if (now_ < 0) { for (now_ = wanted; !track_[now_]; now_ = (now_ + 1) % kStyles) {} }
    if (next_ < 0 && wanted != now_) {                   // (a change during a crossfade waits for its end)
        next_ = wanted; faded_ = 0; at_[next_] = at_[now_];
        if (!stb_vorbis_seek(track_[next_], unsigned(at_[next_]))) { stb_vorbis_seek_start(track_[next_]); at_[next_] = 0; }
    }
    a_.resize(size_t(count) * 2);
    read(now_, a_.data(), count);
    if (next_ >= 0) {
        b_.resize(size_t(count) * 2);
        read(next_, b_.data(), count);
        for (int i = 0; i < count; ++i) {
            const float x = std::min(1.f, float(faded_ + i) / float(kFade)) * 1.5707963f, p = std::cos(x), q = std::sin(x);
            for (int c = 0; c < 2; ++c) a_[size_t(i * 2 + c)] = a_[size_t(i * 2 + c)] * p + b_[size_t(i * 2 + c)] * q;
        }
        if ((faded_ += count) >= kFade) { now_ = next_; next_ = -1; }
    }
    position_ = at_[now_];
    const float step = 1.f / (48000.f * (target > gain_ ? 2.0f : 0.25f));   // in slowly, out quickly
    for (int i = 0; i < count; ++i) {
        gain_ = gain_ < target ? std::min(target, gain_ + step) : std::max(target, gain_ - step);
        for (int c = 0; c < 2; ++c) frames[i * 2 + c] = int16_t(std::lrint(std::clamp(a_[size_t(i * 2 + c)] * gain_, -1.f, 1.f) * 32767.f));
    }
}

}  // namespace vey
