// VeyAmux for PS5 - runs one game in one libretro core, on a thread of its own.
//
// The program calls refresh() once for every refresh of the screen; the core makes its next picture when one is due, so a
// 60 fps game follows the screen exactly, and the sound is stretched the little it takes (inaudibly) to never run dry. The
// program takes the newest picture with take(), and the sound output asks audio(). Cores that draw with the graphics chip get
// Vulkan from core3d.h; OpenGL there is none.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <pthread.h>

#include "achievements.h"
#include "netplay.h"

namespace vey {

struct RetroGame {
    std::string core, rom, title;                      // the core's file, the game's file, the name shown
    std::string systemDir, saveDir, stateDir, optionsDir, tempDir;
    bool stick = true;                                 // the left stick also is the direction buttons
    bool rewind = false;                               // the last minutes are kept, to go back in
    bool resume = true;                                // go on where the game was left
    std::string system, raUser, raToken;               // for RetroAchievements; the last two: who is signed in
};
struct RetroPad { uint32_t buttons = 0; float lx = 0, ly = 0, rx = 0, ry = 0; };   // buttons: bits of RETRO_DEVICE_ID_JOYPAD_*

class RetroPlayer {
public:
    enum class State { Off, Loading, Running, Failed };
    struct Frame { std::vector<uint8_t> rgba; int w = 0, h = 0; float aspect = 4.f / 3; uint64_t number = 0; };

    ~RetroPlayer() { close(); }
    void open(const RetroGame &game);
    void close();                                      // writes the game's save and where it was left; waits for the core
    State state() const { return state_; }
    std::string error();
    void refresh(double hz);                           // the screen shows its next picture
    // the newest picture, if it is newer than out.number. When the core is quick, the one refresh() asked for a moment ago is
    // waited for: it is on the screen a whole refresh earlier
    bool take(Frame &out, bool wait = false);
    void pads(const RetroPad *pads, int count);
    void pause(bool on);
    bool paused() const { return paused_; }
    void audio(int16_t *out, int frames);              // 48 kHz stereo; silence when nothing runs
    // carried out between two pictures
    static constexpr int kSlots = 9;                   // places to save in
    struct Slot { bool used = false; std::string picture; long long when = 0; };        // when: seconds since 1970
    std::vector<Slot> slots() const;                   // as they are on the disk now
    void rewind(bool held) { back_ = held; }
    bool rewinds() const { return game_.rewind; }
    void keepBack(bool on) { keepBack_ = on; }
    void saveState(int slot = 0); void loadState(int slot = 0); void reset(); void nextDisc();
    int discs() const { return discs_; }
    int disc() const { return disc_; }
    struct Note { const Text *text = nullptr; std::string extra; };
    Note message();                                    // something for the player to know, once
    // netplay: two consoles (or a PC with VeyAmux) run the same game with the same emulator, picture for picture
    static constexpr int kNetPort = 55435;
    void host(int port = kNetPort); void join(const std::string &address, int port = kNetPort); void netStop();
    Netplay::State net() const { return net_.state(); }
    int ping() const { return net_.pingMs(); }
    double fps() const { return fps_; }
    std::string coreName();
    void *(*vulkan)() = nullptr;                       // gives vkGetInstanceProcAddr; none: no cores that draw with the graphics chip
    std::function<void(float, float)> rumble;          // from the core's thread, 0..1

    static std::string stem(const std::string &path);  // the file's name without folder and extension
    static std::string statePath(const RetroGame &g, const char *kind);

private:
    friend struct RetroCore;
    static void *entry(void *self);
    void run();
    bool start(std::string &error);
    void command(std::function<void()> f);
    void picture(const void *data, unsigned w, unsigned h, size_t pitch, bool rgba = false);
    void sound(const int16_t *data, size_t frames);
    void shot(const std::string &state);               // the picture beside a state
    void say(const Text &text, const std::string &extra = "");

    RetroGame game_;
    pthread_t thread_{};
    bool started_ = false;
    std::atomic<State> state_{ State::Off };
    std::atomic<bool> quit_{ false }, paused_{ false };
    std::atomic<int> discs_{ 0 }, disc_{ 0 }, pending_{ 0 };   // pending_: 1 write a state, 2 read it; the slot times four is added
    std::atomic<bool> back_{ false }, keepBack_{ true };
    std::atomic<double> fps_{ 60 };
    std::mutex m_;                                     // error_, message_, name_, due_, jobs_, pads_
    std::condition_variable cv_;
    std::string error_, name_; std::deque<Note> notes_; Netplay net_; Achievements cheevos_;
    double due_ = 0;
    std::vector<std::function<void()>> jobs_;
    RetroPad pads_[4], now_[4];
    std::mutex frameM_;
    std::condition_variable frameCv_;
    std::atomic<bool> asked_{ false };                 // a picture is on its way
    std::atomic<float> ms_{ 100 };                     // how long the core takes for one
    Frame frame_;
    // sound: a ring of stereo frames at the core's rate
    std::mutex soundM_;
    std::vector<int16_t> ring_;
    size_t head_ = 0, count_ = 0;
    double rate_ = 48000, speed_ = 1, at_ = 0;
    bool primed_ = false;
};

// one file out of a .zip in memory (stored or deflated): the first whose extension is in `extensions` ("nes|fds")
bool unzip(const std::string &zip, const std::string &extensions, std::string &name, std::vector<uint8_t> &data);

void logTo(const std::string &path);                   // the log people can send: started anew each time VeyAmux starts
void logLine(const char *format, ...) __attribute__((format(printf, 1, 2)));

}  // namespace vey
