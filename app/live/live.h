// A game that is played on another machine: its pictures and sound as they arrive, decoded at once and shown as soon as they are there. Whoever
// brings them (Moonlight now, the clouds later) only hands over what came from the network. No Vulkan and nothing of the console in here.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../media/chip.h"
#include "../media/head.h"
#include "../media/player.h"
#include "../strings.h"
#include "reserve.h"

struct AVCodecContext; struct AVFrame; struct AVPacket;

namespace vey {

class Live {
public:
    enum class State { Closed, Opening, Playing, Ended };
    enum class Codec { H264, Hevc, Av1 };
    struct Info { std::string codec; int width = 0, height = 0; bool chip = false, deep = false; double fps = 0, decodeMs = 0, waitMs = 0; int lost = 0; };       // fps: the pictures that came in the last second; waitMs: from the network to the screen; lost: that never came whole
    ~Live() { close(); }
    ChipRoom *room = nullptr;                          // memory for the console's decoder; none: FFmpeg does it all

    // ---- for whoever brings it (any thread)
    void open();                                       // it is on its way
    void hdr(bool on) { pq_ = on; }                                                 // what comes in ten bits from now on is HDR (BT.2020, PQ), not ordinary colour
    bool pictures(Codec codec, int width, int height, bool deep);                    // what will come (again when its size changes); false: it cannot be decoded
    bool picture(const uint8_t *data, size_t size, bool key);                        // one whole picture; false: a key picture is needed before it can go on
    bool sound(int channels, int streams, int coupled, const uint8_t *mapping);      // Opus, 48 kHz; in the order front left, right, middle, low, back left, right, side left, right
    void heard(const uint8_t *data, int size);         // one packet of it; null: it never came
    void missed(int pictures) { lost_ += pictures; }
    void end(const Text *why);                         // it is over (null: as it should be)
    void close();

    State state() const { return state_; }
    const Text *error() const { return error_; }
    Info info() const;

    // ---- the thread that draws, once for each refresh; the pictures are its until it calls again
    bool moment(double refresh, bool smooth, Player::Moment &out);
    // ---- the sound thread, as Player::audio
    void audio(int16_t *to, int count, int channels = 2, bool head = false);
    bool surround() const { return channels_ > 2; }

private:
    using Clock = std::chrono::steady_clock;
    struct Piece { std::vector<uint8_t> data; bool key; Clock::time_point at; };
    struct Shown { AVFrame *frame = nullptr; Clock::time_point at, there; int64_t number = 0; };             // at: when it came from the network; there: when it was decoded
    static constexpr size_t kWaiting = 4;              // pictures not decoded yet: more than these, and it is too far behind
    void decode(std::shared_ptr<ChipDecoder> chip);
    bool software();
    void clear();
    mutable std::mutex m_; std::condition_variable cv_; std::thread decoder_; std::atomic<bool> decoding_{ false }, stop_{ false }, wantKey_{ true }; std::atomic<State> state_{ State::Closed };
    std::atomic<const Text *> error_{ nullptr }; Codec codec_ = Codec::H264; int width_ = 0, height_ = 0; bool deep_ = false; std::atomic<bool> pq_{ false }, onChip_{ false }, resized_{ false };
    std::shared_ptr<ChipDecoder> chip_; AVCodecContext *video_ = nullptr;
    std::deque<Piece> pieces_; std::deque<Shown> ready_; std::vector<std::vector<uint8_t>> spare_;
    std::deque<Clock::time_point> came_; std::atomic<double> decodeMs_{ 0 }, waitMs_{ 0 }; std::atomic<int> lost_{ 0 };
    Shown before_, now_; int64_t number_ = 0; double part_ = 1, step_ = 1. / 60; int late_ = 0, waited_ = 0;     // (the drawing thread's) the two on the screen, how far between them, and the time between them
    std::mutex soundM_; AVCodecContext *opus_ = nullptr; AVFrame *opusFrame_ = nullptr; std::atomic<int> channels_{ 2 }; Reserve heard_; Head head_; int packet_ = 240;
};

}  // namespace vey
