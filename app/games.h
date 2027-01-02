// The installed games, from VeyAmux's helper (helper/veyamuxd.c). A title cannot see the console's games or start one
// itself: the helper is a small payload that lists them, hands over their pictures and starts the one that is picked.
// It only answers this console (127.0.0.1). Everything here runs on a thread of its own; the page reads snapshots.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace vey {

struct Game { std::string id, name; uint32_t icon = 0; bool app = false; int64_t played = 0, screen = -1; bool only60() const { return screen >= 0 && !(screen & 0x40); } };      // icon: the picture's size in bytes, 0 = none; app: a media app, not a game; played: when, seconds since 1970 (0: unknown); screen: its attribute3 (-1: unknown): the console gives 120 Hz only to a game that says it can

class Games {
public:
    enum class State { Looking, NoHelper, Ready };
    struct Picture { std::string id; int size = 0; std::vector<uint8_t> rgba; };   // size x size
    ~Games();
    std::string helper;                                        // the helper's file: sent to the console's ELF loader when it does not answer
    void refresh();                                            // look for the helper and read the list again
    State state();
    std::vector<Game> list();
    void want(const std::string &id);                          // fetch this game's picture (once)
    void forget(const std::string &id);                       // its picture is gone: want() fetches it again
    bool take(Picture &out);                                   // a picture that has arrived
    void start(const std::string &id, int way, bool panel = false);        // way: 0 as usual, 1 with frame generation, 1 + n with old screen n (crt_looks.h), then frame generation and SGSR 1, and SGSR 1 alone (app.h's Way...); panel: how many pictures a second, over the game
    void nexhen(bool on);                                      // mind nexHEN, when it runs beside us (helper/nexhen.h)
    bool nexhenThere();                                        // it was there when the helper was asked last
    enum class Launch { None, Asked, Accepted, Refused };
    Launch launch(std::string *why = nullptr);
    static constexpr int kPicture = 512;

private:
    struct Job { int kind; std::string id; int way = 0; bool panel = false; };   // 0 list, 1 picture, 2 start, 3 nexHEN
    void run();
    void push(Job job, bool first);
    bool wake();
    bool ask(const std::string &line, std::string &head, std::vector<uint8_t> *body);
    std::mutex m_;
    std::condition_variable cv_;
    std::thread thread_;
    std::deque<Job> jobs_;
    std::deque<Picture> pictures_;
    std::vector<Game> games_;
    std::vector<std::string> wanted_;
    State state_ = State::Looking;
    Launch launch_ = Launch::None;
    std::string why_;
    bool quit_ = false, nexhen_ = true, nexhenThere_ = false;
};

bool sendToLoader(const std::string &path, const char *name, int *connection = nullptr);   // a payload of ours to the console's ELF loader
std::vector<Game> parseGames(const std::string &text);         // the helper's list: "id \t name \t picture bytes \t game or app \t last played" a line

}  // namespace vey
