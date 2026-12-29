// A Twitch broadcast without its advertisements. Twitch sews them into the broadcast itself, as parts of the same list, so no filter on addresses
// can stop them. What does is the way of "vaft" (github.com/pixeltris/TwitchAdSolutions, now github.com/Helli24/TwitchAdSolutions, both MIT): when a
// list has advertisements in it, the same broadcast is taken from a list that has none, and it goes on from there. Since November 2026 Twitch sews
// them into nearly every kind of player's list at once; but the recording it makes of a broadcast while it is on never has any, carries the same
// pictures with the same times, and lies some seconds behind (found and measured by Purple AdBlock, github.com/arthurbolsoni/Purple-adblock, Apache-2.0).
// On top of that, one rule without exception: a part that Twitch does not itself call live never leaves this class. When there is no list without
// advertisements, there is a wait instead.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "../media/hls.h"

namespace vey {

class TwitchLive : public Stream {
public:
    enum Kind { Embed, Recording, Phone, Popout, Small, Kinds };      // who asks, in the order they are tried; Small has 360 lines at most
    using Ask = std::function<int(int kind, const std::atomic<bool> &stop, std::string &list)>;      // a new visit's first list, and what the server said
    struct Part { std::string url; double at = 0, length = 0; bool ad = false; };                    // at: the time of day it was sent
    struct List { std::vector<Part> parts; bool over = false, sewn = false, locked = false, dated = false; double target = 2, zero = 0; std::string head; bool clean() const { return !parts.empty() && !parts.back().ad; } };
    static List understand(const std::string &text, const std::string &url, double zero = 0);       // zero: the time of day the broadcast began, for a list that only counts from there
    static double when(const std::string &iso);                // seconds ("": -1)
    static double stamp(const std::string &body);              // when the first picture of a part is shown, in its own time (-1: it does not say)
    static bool cut(std::string &body, double from);           // what lies before the whole picture at `from` (in its own time) goes; false: there is none

    TwitchLive(Ask ask, std::string first, std::vector<std::string> headers, int height) : ask_(std::move(ask)), first_(std::move(first)), headers_(std::move(headers)), height_(height) {}
    bool begin(double, std::string &error) override;
    int read(uint8_t *to, int count) override;
    int64_t position() const override { return done_; }
    void stop() override { stop_ = true; }
    void close() override { body_.clear(); at_ = 0; }

    bool goesOn();                                             // read() came to an end only because what follows must be opened anew: it can be, now
    bool waits() const { return waits_; }                      // there are only advertisements at the moment
    double behind() const { return behind_; }                  // how far behind the newest part it began
    int spared() const { return spared_; }                     // how many times it went around them

private:
    struct Way { std::string url; int height = 0, rate = 0; };
    net::Reply get(const std::string &url); bool rest(double seconds); int ways(int kind); bool look(int kind, List &out); void take(int kind, List &&l); bool around(bool ads); void home(); const Part *next() const; bool fill(bool first);
    Ask ask_; std::string first_; std::vector<std::string> headers_; int height_; net::Line line_; std::atomic<bool> stop_{ false }, waits_{ false }, anew_{ false }; std::atomic<double> behind_{ 0 }; std::atomic<int> spared_{ 0 };
    Way way_[Kinds], playing_, wanted_; int now_ = Embed, home_ = Embed; List list_; std::string head_, body_; size_t at_ = 0; int64_t done_ = 0;
    double last_ = 0, played_ = 0, off_ = 1e9, hunt_ = 0, home_at_ = 0, seen_ = 0, idle_ = 0, zero_ = 0, none_ = 0; int gone_ = 0, ended_ = 0, said_ = 200, far_ = 0;      // last_: up to when it was read; played_: up to when it was given on; off_: a part's own time against the time of day
};

}  // namespace vey
