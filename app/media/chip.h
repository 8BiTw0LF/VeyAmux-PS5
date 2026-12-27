// The console's own video decoder (libSceVideodec2) for H.264, HEVC and VP9, used like one of FFmpeg's. The pictures are written straight into
// memory the graphics chip reads (ChipRoom), so the processor never touches them. How it is called, and what it does not cope with, is known from
// ProsperoLight (BlackBearReloaded) and EVO Player (both GPL-3.0). Whatever it refuses is left to FFmpeg.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

struct AVBSFContext; struct AVCodecParameters; struct AVFrame; struct AVPacket;

namespace vey {

class ChipRoom {                                       // memory both can reach, given by whoever draws
public:
    virtual ~ChipRoom() = default;
    virtual bool make(size_t bytes, int count, uint8_t **at) = 0;      // any thread; it stays until the next film
};

// ---- what is done to the film's own bytes first (no console needed)
namespace stream {
int hevcKind(const uint8_t *au, size_t size);          // the kind of the first slice (0..31), -1: none
// without what the decoder refuses: Dolby Vision's extra layer, and a parameter set that a later one in the same picture replaces
void hevcClean(const uint8_t *au, size_t size, std::vector<uint8_t> &out);
// the first picture after a jump must be a key picture with the parameter sets: false: not one; true: `out` is it, with `sets` put in when it has none
bool begins(bool hevc, bool key, const uint8_t *au, size_t size, const std::vector<uint8_t> &sets, std::vector<uint8_t> &out);
bool vp9Shown(const uint8_t *frame, size_t size);      // false: a picture only others are made from
}

class ChipDecoder {
public:
    ChipDecoder(); ~ChipDecoder();
    // live: a game as it is played somewhere else. Each picture is asked for at once, and one that fails makes it wait for the next key picture (lost())
    bool open(const AVCodecParameters *p, ChipRoom &room, std::string &error, bool live = false);
    void close();                                      // (every picture it gave is let go of first)
    int send(const AVPacket *p);                       // 0 or an error, as avcodec_send_packet; null: the end
    int receive(AVFrame *out);                         // 0, AVERROR(EAGAIN) or AVERROR_EOF
    bool again();                                      // elsewhere in the film: starts anew
    // a call that never comes back: leave() gives the decoder up for good, and the thread in it finds out through left()
    bool stuck() const; void leave(); bool left() const { return left_; }
    bool lost() const { return start_; }               // nothing more comes before a key picture
    static bool given();                               // given up earlier: not used again until VeyAmux is started anew

private:
    struct Console; struct Slots;
    static constexpr int kSlots = 14, kInputs = 4;     // a slot is used again when 13 others have been: whoever still reads it is long done
    static constexpr size_t kInput = size_t(8) << 20;
    int one(const uint8_t *au, size_t size, int64_t pts, bool shown, bool marked);
    int take(const void *output);
    void mark(int i); bool written(int i) const;       // VP9: whether the chip put a picture in a slot, or only says so
    int slot();                                        // the one used longest ago that nobody holds
    bool drain();                                      // one more of what is still in there, after the end
    bool filter();
    template <class F> int call(F f);
    std::unique_ptr<Console> c_; std::shared_ptr<Slots> slots_; std::vector<AVFrame *> ready_; std::multiset<int64_t> times_;
    AVCodecParameters *p_ = nullptr; AVBSFContext *filter_ = nullptr; const char *filterName_ = nullptr; AVPacket *in_ = nullptr, *out_ = nullptr; std::vector<uint8_t> clean_, first_, sets_;
    int waited_ = 0, inputs_ = 0, given_ = 0, hidden_ = 0, bad_ = 0, badKeys_ = 0; bool hevc_ = false, vp9_ = false, deep_ = false, lead_ = true, start_ = true, needKey_ = false, ended_ = false, told_ = false, live_ = false, failed_ = false;
    std::atomic<int64_t> since_{ 0 }; std::atomic<bool> left_{ false };
};

}  // namespace vey
