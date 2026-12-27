// YouTube without advertisements, in VeyAmux itself. What it can do follows TizenTube (github.com/reisxd/TizenTube): no ads, SponsorBlock, better
// titles (DeArrow), speed, a queue, no Shorts, nothing that was seen. How YouTube is asked follows SmartTube's TV clients the way PStube
// (github.com/leetlamer/PStube) does it on this console; both GPL-3.0 or MIT. Nothing here goes past a lock: what YouTube only sells is not shown.
// Signing in is YouTube's own for televisions (a code at youtube.com/activate); the key lies in one file that only VeyAmux reads.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../media/stream.h"
#include "../strings.h"

namespace vey {

struct TubeItem {
    enum Kind { Video, Channel, List } kind = Video;
    std::string id, title, channel, channelId, detail, badge, picture, pictureFile, params, list;       // id: the video, or what is browsed; list: the playlist it was found in
    int seen = 0; bool live = false, soon = false, tall = false;        // seen: percent; tall: a Short
};
struct TubeRow { std::string title; const Text *name = nullptr; std::vector<TubeItem> items; std::string more; };
struct TubePage { std::vector<TubeRow> rows; std::string more; };
struct TubeSkip { double from, to; std::string kind; bool byItself; };      // SponsorBlock's: skipped by itself, or offered

namespace tube {
TubePage read(const std::string &json);                // everything that is to be watched in an answer, row by row; advertisements are left out
struct Format { int tag = 0, width = 0, height = 0, fps = 0, bits = 0; int64_t size = 0; std::string kind, url, modified, tags; bool hdr = false, locked = false, first = false, dubbed = false; };       // kind: "vp9", "h264", "av1", "aac", "opus"; first: the sound the video was made with
struct Answer {                                        // what YouTube says about one video
    std::string status, reason, id, title, channel, channelId, detail, hls, sabr, config, watched, played, visitor; bool live = false, soon = false; double length = 0;
    std::vector<Format> formats; struct Words { std::string name, language, url; bool made; }; std::vector<Words> words;       // made: written by a machine
};
Answer understand(const std::string &json);
bool pick(const Answer &a, int height, bool sabr, Format &picture, Format &sound);                    // the best the console can show; sabr: also those without an address
std::vector<TubeSkip> skips(const std::string &json, const std::string &id);
std::string titleFrom(const std::string &json, const std::string &id);                               // DeArrow's title ("": none)
bool television(const std::string &script, std::string &id, std::string &secret);                     // who YouTube's own TV app says it is
std::vector<std::string> scripts(const std::string &page);                                           // where a page's or a script's further scripts lie: "/s/..."
}  // namespace tube

class YouTube {
public:
    enum Place { Search, Home, Subscriptions, History, Lists, Liked, Gaming, Music, News, LiveNow, Queue, Options, Account, Places };
    struct View {
        std::vector<TubeRow> rows; bool busy = false, signedIn = false; int number = 0;                // number: counts up when the rows are other ones
        std::string code, address, title; const Text *message = nullptr;
    };
    struct Wish { int height = 2160; bool skip = true, all = false, titles = true, shorts = false, unseen = false; };           // all: intros and endings are skipped by themselves too
    ~YouTube();
    void wants(const Wish &w, int language);
    void open(const std::string &folder);
    bool view(View &out, int &seen);                   // false: nothing is new since `seen`
    void go(Place p, const std::string &words = "");   // words: for Search
    void enter(const TubeItem &item);                  // a channel or a playlist
    bool back(); void again(); void more(int row);     // more: the row (or the page, -1) goes on
    void want(const TubeItem &item);                   // its picture is on the screen
    void signIn(); void signOut();

    void line(const TubeItem &item);                   // into the queue, or out of it
    bool inLine(const std::string &id);

    enum class State { None, Looking, Ready, Failed };
    void play(const TubeItem &item, double from);      // then state() says when reel() has it
    State state(); Reel reel(); const Text *why(std::string &more);
    TubeItem now(); std::vector<TubeSkip> skips(); std::vector<std::pair<std::string, std::string>> takeSubtitles();
    bool next(TubeItem &out);                          // the queue's first, else what YouTube suggests
    void refused();                                    // what reel() gave does not come: another way the next time
    void progress(double at, double duration, bool ended = false); void stop();
    void like(int which); void subscribe(bool on);     // 1 good, -1 bad, 0 neither
    int liked(); bool subscribed();

private:
    struct Level { Place place; std::string id, params, words, title; };
    struct Voice { const char *tag, *name, *version, *number, *agent, *model, *system, *browser, *browserVersion; };
    void work(int which); void push(int which, std::function<void()> job); void load(); void save();
    void show(Level l, bool deeper); void list(Level l, int number); void done(TubePage p, int number, const Text *message);
    std::string ask(int voice, const std::string &endpoint, const std::string &fields, int &status, bool mine, int seconds = 20, const std::string &visitor = "", net::Line *line = nullptr);
    std::string token();                               // a fresh access key ("": not signed in)
    void clean(TubePage &p); void code(int number); bool television(); std::string agent(); void about(net::Line &line, bool mine);
    void look(TubeItem item, double from, int film); void extras(TubeItem item, int film); void picture();
    static const Voice kVoices[5];

    Wish wish_; std::atomic<int> language_{ 0 }; Wish wishes(); std::string folder_; std::mutex m_; std::condition_variable cv_; std::thread threads_[4]; std::deque<std::function<void()>> jobs_[4]; std::atomic<bool> quit_{ false };       // 0 lists, 1 pictures, 2 the video, 3 what is told to YouTube
    std::atomic<int> changes_{ 1 }, number_{ 0 }, sign_{ 0 }, film_{ 0 }; std::vector<Level> levels_; View view_; std::deque<TubeItem> queue_; std::string pageMore_;
    std::string clientId_, clientSecret_, refresh_, access_, device_, agent_; double accessUntil_ = 0; std::mutex keyM_;
    struct Known { std::string version, visitor, script; int stamp = 0; double until = 0; } known_[2]; int lastVoice_ = 0; double shut_[5] = {}, shutParts_ = 0; bool inParts_ = false;     // [1]: signed in; shut_: until when a voice's videos are not asked for, as they were refused
    std::deque<TubeItem> wanted_; std::map<std::string, std::string> files_, titles_; std::set<std::string> asked_;
    State state_ = State::None; Reel reel_; const Text *why_ = nullptr; std::string whyMore_; TubeItem now_, next_; bool hasNext_ = false; std::vector<TubeSkip> skips_; std::vector<std::pair<std::string, std::string>> words_;
    struct Seen { TubeItem item; double at, length; }; std::deque<Seen> seen_; void keepSeen();      // on this console, the last one first
    int liked_ = 0; bool subscribed_ = false; std::string watched_, nonce_; double told_ = 0, at_ = 0, from_ = 0, length_ = 0;
};

}  // namespace vey
