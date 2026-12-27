// VeyAmux for PS5: netplay for retro games, between two VeyAmux running the same game with the same emulator.
//
// Lockstep with an input delay (no rollback): the host is player 1, the one who joins player 2. On joining, the host
// checks that it is the same emulator and the same game file, measures the round trip, picks the delay (in frames)
// and sends its state; from then on each side sends its controller for the frame `delay` frames ahead and runs a frame
// only once both controllers for it are there, so both run exactly the same frames. Every 2 seconds the host sends a
// checksum of its state; if the other side's differs, it gets the host's state again (and catches up silently).
//
// Everything here runs on the emulator's thread, between frames (retro.cpp), over one TCP connection. The file is VeyAmux for Linux's
// (src/RetroNetplay.h) and speaks the same: a PS5 and a PC can play together.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "strings.h"

namespace vey {

struct NetInput { uint32_t buttons[2]{}; int16_t axes[2][4]{}; };

class Netplay {
public:
    enum State { Off = 0, Waiting = 1, Connecting = 2, Playing = 3 };
    struct Hooks {
        std::string core;                 // the emulator's name and version
        uint64_t romSize = 0;
        uint32_t romCrc = 0;              // of the game file's first 4 MB
        double fps = 60;
        std::function<bool(std::vector<uint8_t>&)> serialize;
        std::function<bool(const std::vector<uint8_t>&)> unserialize;
        std::function<void(const NetInput&)> runSilent;   // one frame with these controllers, no picture or sound
        std::function<bool()> abort;                       // the game is being closed
        std::function<void(const Text&, const std::string&)> say;   // a message for the player, and what follows it
    };
    ~Netplay() { stop(); }
    bool host(int port, std::string& error);
    bool join(const std::string& host, int port, std::string& error);
    void stop(const std::string& why = {});
    bool active() const { return state_.load() != Off; }
    bool playing() const { return state_.load() == Playing; }
    State state() const { return State(state_.load()); }
    int pingMs() const { return ping_.load(); }
    int delay() const { return delay_.load(); }
    int localPort() const { return port_.load(); }
    // before each frame: local = this side's controller (player 1's bits / sticks). Returns true while playing, with
    // both players' controllers for this frame in 'out' (the frame then runs with them); false: run as usual.
    bool step(Hooks& h, uint32_t localButtons, const int16_t localAxes[4], NetInput& out);
    // after the frame ran (the host's checksums)
    void after(Hooks& h);

    static uint32_t crc32(const uint8_t* p, size_t n, uint32_t crc = 0);

private:
    enum Msg : uint8_t { Hello = 1, Reject, Ping, Pong, Start, StateMsg, Input, Crc, Resync, Bye };
    bool send(Msg type, const std::vector<uint8_t>& payload);
    bool pump(Hooks& h, int timeoutMs);        // reads and handles what has come; false: the connection is gone
    void handle(Hooks& h, Msg type, const std::vector<uint8_t>& p);
    void begin(int delay);
    void drop();                               // the host: this connection is not a player
    void applyState(Hooks& h, uint32_t frame, std::vector<uint8_t>&& st);
    void sendState(Hooks& h);
    int listen_ = -1, sock_ = -1;
    bool isHost_ = false, connected_ = false, helloSent_ = false;
    bool helloOk_ = false;                      // the host has checked who is at the other end
    std::atomic<int> state_{Off}, ping_{0}, delay_{0}, port_{0};
    std::vector<uint8_t> in_;
    uint32_t frame_ = 0;                        // the next frame to run (counted from the start of play)
    std::map<uint32_t, NetInput> inputs_;       // per frame: what is known (both players' parts arrive separately)
    std::map<uint32_t, uint8_t> have_;          // bit 0 player 1, bit 1 player 2
    std::deque<std::pair<uint32_t, NetInput>> ran_;   // frames already run, for catching up after a state
    std::map<uint32_t, uint32_t> myCrc_, hostCrc_;
    bool pendingState_ = false; uint32_t pendingFrame_ = 0; std::vector<uint8_t> pendingBytes_;
    bool resyncAsked_ = false, sendStateNext_ = false;
    int64_t pingSent_ = 0, acceptedAt_ = 0;
    std::string lastReject_;
};

} // namespace vey
