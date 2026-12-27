// YouTube's own way to send a video ("SABR"): a question about what comes next for every few seconds, answered with pieces of the picture's or the
// sound's file. The fields and the checks are PStube's (github.com/leetlamer/PStube, experimental/native-decoder/live_sabr.h and vod_sabr_input.h,
// GPL-3.0-or-later), which follows SmartTube.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

#include "../media/stream.h"

namespace vey::sabr {

struct Track { std::string url, agent, config, video, version, picture, sound; unsigned client = 0, pictureTag = 0, soundTag = 0, bitrate = 0, soundBitrate = 128000, height = 0; };     // picture, sound: format() of the two
std::string format(unsigned tag, const std::string &modified, const std::string &tags);
std::string bytes(const std::string &base64);          // the configuration that comes with a video ("": not one)
bool google(const std::string &url);                   // a server that YouTube's videos lie on

class Pieces : public Stream {
public:
    Pieces(Track t, bool sound) : track_(std::move(t)), sound_(sound) { line_.cookies = false; }
    bool begin(double at, std::string &error) override;
    int read(uint8_t *to, int count) override;
    int64_t position() const override { return done_; }
    bool timed() const override { return true; }
    bool unsure() const { return unsure_; }            // YouTube gives it, but may ask for proof of its own app before long
    bool refused() const override { return refused_; }
    void stop() override { stop_ = true; }
    void close() override { body_.clear(); chunks_.clear(); }

private:
    struct Place { uint64_t start = 0, length = 0, number = 0; bool valid = false; };
    bool fill(); std::string question() const; bool answer(std::string_view body);
    Track track_; bool sound_; net::Line line_; std::atomic<bool> stop_{ false };
    std::atomic<bool> refused_{ false }, unsure_{ false }; std::string url_, cookie_, body_, error_; std::vector<std::string_view> chunks_; size_t chunk_ = 0; int64_t done_ = 0; double from_ = -1;
    Place first_, last_; uint64_t next_ = 0, asked_ = 0, lastNumber_ = UINT64_MAX, wait_ = 0; bool begun_ = false, ended_ = false, moved_ = false, sameHead_ = false;
};

}  // namespace vey::sabr
