// Moonlight: games and the desktop of a PC that runs Sunshine (or an old GeForce Experience), as in VeyAmux for Linux (src/Moonlight.cpp). The
// protocol is moonlight-common-c's (external/, GPL-3.0); pairing, the list of games and starting one are written after moonlight-qt. A PC is known by
// the certificate it gave when it was paired, and by nothing else. This console's key and the PCs' lie in one file that only VeyAmux reads.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../strings.h"
#include "live.h"

namespace vey {

namespace moonlight {
struct Identity { std::string certificate, key, id; bool valid() const { return !certificate.empty() && !key.empty() && !id.empty(); } };
Identity makeIdentity();                               // takes a second or two
struct Host {
    std::string id, name, address, version, gfe, certificate, mac; int http = 47989, https = 47984, codecs = 0, running = 0; bool paired = false;       // certificate: from pairing; running: the game on it (0: none)
};
struct Game { int id = 0; std::string name; };
struct Choice { int height = 1080, fps = 60, mbit = 0; bool hdr = false; };                              // mbit 0: what fits the picture
enum class Error { None, Silent, NotOne, Forgotten, Changed, WrongPin, Busy, Refused, OtherGame, Network };
// (all of them wait for the PC; `stop` breaks them off)
Error ask(const Identity &me, const std::string &address, Host &host, const std::atomic<bool> *stop);
Error pair(const Identity &me, Host &host, const std::string &pin, const std::atomic<bool> *stop);         // until the four digits are typed there
Error games(const Identity &me, const Host &host, std::vector<Game> &out, const std::atomic<bool> *stop);
Error picture(const Identity &me, const Host &host, int game, std::string &png, const std::atomic<bool> *stop);
Error quit(const Identity &me, const Host &host, const std::atomic<bool> *stop);
bool wake(const Host &host);
std::vector<std::string> find(double seconds, const std::atomic<bool> *stop);          // the addresses of the PCs at home that answer
}  // namespace moonlight

struct LivePad { uint32_t buttons = 0; float lx = 0, ly = 0, rx = 0, ry = 0, l2 = 0, r2 = 0; bool here = false; float pull[3] = {}, turn[3] = {}; int touches = 0; struct { float x, y; int id; } touch[2] = {}; };       // buttons: PAD_*, and the two below
constexpr uint32_t kPadSelect = 1u << 29, kPadGuide = 1u << 30;

class Moonlight {
public:
    struct Item { enum Kind { Pc, Add, Found, Game } kind = Pc; std::string name, key, pictureFile; bool online = false, paired = false, running = false, canWake = false; int game = 0; };
    struct View { std::vector<Item> items; bool inPc = false, busy = false; std::string pc, pin; const Text *message = nullptr; std::string running; int number = 0; };
    ~Moonlight();
    Live *live = nullptr;
    void open(const std::string &folder);              // where its file and the pictures are kept; asks the PCs how they are
    View view();
    void refresh();                                    // looks for PCs again, or asks this one for its games again
    void add(const std::string &address);
    void enter(int item);                              // a PC: its games (paired first, woken first, if need be)
    bool back();                                       // false at the top
    void forget(int item);
    void quitGame();                                   // the one that runs on the PC that is open
    void want(int item);                               // its picture is on the screen
    bool play(int item, const moonlight::Choice &c, bool surround);                    // then `live` says how it goes
    bool again(const std::string &pc, int game, const moonlight::Choice &c, bool surround);      // a game that was played before, straight away
    std::string openPc();                              // the one whose games are shown
    void leave();                                      // the game stays open on the PC
    void pads(const LivePad *pads, int count);         // (the drawing thread) what the controllers do
    std::function<void(int player, float strong, float weak)> rumble; std::function<void(int player, const uint8_t *commands)> triggers;      // from the network's thread; triggers: chip-ready, 120 bytes
    int ping() const;                                  // ms (-1: unknown)

private:
    struct Pc { moonlight::Host host; bool online = false, asked = false; std::vector<moonlight::Game> games; };
    void work(int which); void push(int which, std::function<void()> job);
    void load(); void save(); void make(); void look(bool find); void say(const Text *t); void list(const std::string &id, int number);
    Pc *pc(const std::string &id);
    bool begin(const std::string &pc, int game, const moonlight::Choice &c, bool surround); void start(moonlight::Host host, int game, moonlight::Choice c, bool surround);
    std::string folder_; moonlight::Identity me_;
    std::mutex m_; std::condition_variable cv_; std::thread threads_[2]; std::deque<std::function<void()>> jobs_[2]; std::atomic<bool> quit_{ false }, stop_{ false };     // 0: the PCs; 1: pictures
    std::vector<Pc> pcs_; std::vector<std::string> found_; std::string open_, pin_; const Text *message_ = nullptr; int number_ = 0, busy_ = 0; std::map<std::string, std::string> pictures_; std::set<std::string> asked_;
    std::thread starter_; std::atomic<bool> starting_{ false }; bool started_ = false;
    LivePad last_[4]; uint32_t arrived_ = 0; void feel(int pad, const LivePad &from, const LivePad &to);
};

}  // namespace vey
