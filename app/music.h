// The start music: one tune in four styles of the same length. A new theme's style takes over at the very sample the old one
// has reached, with a crossfade (as in VeyAmux for Linux, src/MusicTrack.h). fill() runs on the sound thread.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct stb_vorbis;

namespace vey {

class Music {
public:
    static constexpr int kStyles = 4, kFade = 48000 * 12 / 10;
    ~Music();
    bool load(const std::string (&files)[kStyles]);
    void setStyle(int s) { wanted_ = s; }
    void setPlaying(bool on) { playing_ = on; }
    void setVolume(float v) { volume_ = v; }
    void fill(int16_t *frames, int count);              // 48 kHz stereo
    int64_t position() const { return position_; }

private:
    void read(int style, float *out, int count);        // the next samples; goes on from the start at the end
    std::vector<unsigned char> data_[kStyles];
    stb_vorbis *track_[kStyles] = {};
    int64_t length_ = 0, at_[kStyles] = {};
    std::atomic<int64_t> position_{ 0 };
    std::atomic<int> wanted_{ 0 };
    std::atomic<bool> playing_{ true };
    std::atomic<float> volume_{ 0.35f };
    int now_ = -1, next_ = -1, faded_ = 0;
    float gain_ = 0;                                    // glides to the volume, or to nothing in a pause
    std::vector<float> a_, b_;
};

}  // namespace vey
