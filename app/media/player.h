// Plays a film: reads it from a server or a file, decodes it with FFmpeg, and has the two pictures ready that a moment lies between. The sound is
// the clock. No Vulkan and nothing of the console in here.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "chip.h"
#include "head.h"
#include "stream.h"
#include "stretch.h"

struct AVFrame; struct AVPacket; struct AVCodecContext; struct AVFormatContext; struct SwrContext;

namespace vey {

class Player {
public:
    enum class State { Closed, Opening, Playing, Ended, Failed };
    struct Moment { const AVFrame *from = nullptr, *to = nullptr; int64_t number = 0; double part = 0, step = 0; };     // from is picture `number`, to the one after it (or null); part: how far between them, 0..1; step: the time between them
    struct Info { int width = 0, height = 0; double rate = 0, aspect = 0; std::string video, sound; bool hdr = false, chip = false; };        // chip: decoded by the console's own decoder
    ~Player() { close(); }
    ChipRoom *room = nullptr;                          // memory for the console's decoder; none: FFmpeg does it all
    void open(const std::string &url, const std::vector<std::string> &headers, double start);
    void open(const Reel &reel);
    void close();
    void setSpeed(double times) { speed_ = times; }    // 1: as it is; the pitch stays
    double speed() const { return speed_; }
    State state() const { return state_; }
    std::string error();
    bool refused() const { return (reel_.picture && reel_.picture->refused()) || (reel_.sound && reel_.sound->refused()); }      // why it failed: the server said no
    bool waiting() const { return waiting_; }          // for the network
    void pause(bool on) { paused_ = on; }
    bool paused() const { return paused_; }
    void seek(double to);
    double position() const { return seekTo_ >= 0 ? seekTo_.load() : clock_.load(); }
    double duration() const { return duration_; }
    Info info();

    // sound and subtitles to choose from (-1: no subtitles)
    std::vector<std::string> sounds(), subtitles();
    int sound() const { return sound_; }
    int subtitle() const { return subtitle_; }
    void setSound(int i); void setSubtitle(int i) { subtitle_ = i; }
    void addSubtitle(const std::string &name, const std::string &file);              // a subtitle file's text
    std::string line();                                // what is said now

    // for the thread that draws: goes `dt` seconds on. The pictures are its until it calls again
    // refresh: the screen's rate. Each picture then stays for as many refreshes as the others, whatever the sound's clock does in between (0: not)
    bool moment(double dt, Moment &out, double refresh = 0);
    // for the sound thread, 48 kHz, added to what is there. channels: 2, or 8 in the console's order (front left, right, middle, low, side left,
    // right, back left, right). head: a film in surround is made for headphones (two channels)
    void audio(int16_t *to, int count, int channels = 2, bool head = false);
    bool surround() const { return heardWide_; }       // the film's sound has more than two channels

private:
    struct Line { double from, to; std::string text; };
    struct Words { std::string name; int stream; std::vector<Line> lines; };
    struct Shown { AVFrame *frame; double at; int64_t number; int serial; };
    struct Piece { AVPacket *packet; int serial; };    // packet null: the end
    void begin(const Reel &reel, const std::string &path);
    void read(Reel reel, std::string path);
    void decode();
    void software(const std::string &why);             // (decoding thread) FFmpeg goes on where the chip gave up
    bool sounding(AVFormatContext *f, int stream);     // (reading thread) opens this one's decoder
    void hear(AVFrame *frame, double base);
    void pump(); int mix(int16_t *to, int count, int channels, bool head);           // (the sound's own thread) keeps some of it ready, so that nothing else can make it wait
    double pace(double t, double dt, double refresh);                                // (m_ held)
    void clear();                                      // everything on its way (m_ held)
    void fail(const std::string &why);

    Reel reel_; std::thread reader_, decoder_, pump_; std::atomic<bool> decoding_{ false }; std::shared_ptr<ChipDecoder> chip_;
    std::mutex m_; std::condition_variable cv_;
    std::atomic<State> state_{ State::Closed }; std::atomic<bool> stop_{ false }, paused_{ false }, waiting_{ true };
    std::atomic<double> seekTo_{ -1 }, clock_{ 0 }, duration_{ 0 };
    std::string error_; Info info_;
    std::deque<Piece> pieces_; size_t bytes_ = 0; double read_ = 0;                  // read_: the last piece's time
    std::deque<Shown> shown_; int64_t numbered_ = 0; int serial_ = 0; double from_ = 0; bool videoEnd_ = false, allRead_ = false;     // from_: what lies before it is not shown (after a seek)
    AVCodecContext *video_ = nullptr, *speaker_ = nullptr; SwrContext *mixer_ = nullptr; double videoBase_ = 0, begin_ = 0, shift_ = 0; int mixLayout_ = 0, mixRate_ = 0, mixFormat_ = -1;
    std::atomic<bool> heardWide_{ false }; int heardOf_ = 2; Head head_;               // heardOf_: the channels in heard_, 2 or 8 (FFmpeg's order)
    size_t heardCount() const { return (heard_.size() - heardAt_) / size_t(heardOf_); }
    std::vector<int16_t> heard_; size_t heardAt_ = 0; double heardTime_ = 0; bool rolling_ = false, silent_ = true;      // heard_[heardAt_..]: what comes, heardTime_: when its first lies
    std::vector<int> soundStreams_; std::vector<std::string> soundNames_; std::atomic<int> sound_{ 0 }, wantedSound_{ -1 }, subtitle_{ -1 };
    std::vector<Words> words_;
    static constexpr int kBlock = 256, kBlocks = 8, kReady = 6;                       // 32 ms are kept ready
    struct Block { int16_t s[kBlock * 8]; int count, channels; unsigned epoch; } block_[kBlocks];
    std::atomic<unsigned> put_{ 0 }, got_{ 0 }, epoch_{ 0 }; std::atomic<int> ready_{ 0 }, channels_{ 2 }, dry_{ 0 }; std::atomic<bool> forHead_{ false }, sounding_{ false };      // epoch_: what was made before it is not heard any more; dry_: how often there was nothing
    int blockAt_ = 0, rise_ = 0; unsigned heardEpoch_ = 0; bool heardLast_ = false; int16_t last_[8] = {};       // (the console's sound thread's)
    double seen_ = 0; bool paced_ = false; int moved_ = 0;                            // seen_: the clock the pictures go by; moved_: how often it was put right
    std::atomic<double> speed_{ 1 }; Stretch stretch_; std::vector<int16_t> stretched_;
    int counted_ = 0; bool heardOn_ = false;           // counted_: the serial of the last picture that got a number
};

}  // namespace vey
