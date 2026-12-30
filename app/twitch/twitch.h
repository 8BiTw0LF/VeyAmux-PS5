// Twitch without advertisements, in VeyAmux itself. What is asked for, and how, follows Twispero (github.com/unicxrn/twispero, GPL-3.0-or-later): what
// is live, categories, search, a channel's past broadcasts and clips, and its chat. How the advertisements are kept out: live.h. Nobody has
// to sign in: the channels that are followed lie on this console, together with those of the account for whoever wants that (account.h). Nothing here goes past a lock: what is for subscribers only, or not for this country, says so.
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

#include "../tube/tube.h"
#include "account.h"
#include "live.h"

namespace vey {

struct Said { std::string id, who, name, text; uint32_t color = 0xffffff; double at = 0; };       // a line in the chat
namespace twitch { bool heard(const std::string &line, std::deque<Said> &all, std::string &answer); }      // a line from the chat's server; true: something is new

class Twitch : public Site {
public:
    enum Place { Search, Followed, LiveNow, Categories, Options, Account, Places };
    ~Twitch() override;
    void wants(int height, bool own, bool chat, int language);          // own: only broadcasts in the language the console speaks
    void open(const std::string &folder) override; bool view(View &out, int &seen) override; void go(int place, const std::string &words = "") override; void enter(const TubeItem &item) override;
    bool back() override; void again() override; void more(int row) override; void want(const TubeItem &item) override;
    void line(const TubeItem &item) override; bool inLine(const TubeItem &item) override;       // the channel is followed
    void play(const TubeItem &item, double from) override; State state() override; Reel reel() override; const Text *why(std::string &more) override; TubeItem now() override;
    bool goesOn() override; void progress(double at, double duration, bool ended = false) override; void stop() override;
    bool chat(std::deque<Said> &out, int &seen);         // as late as the picture is
    bool canSignIn() { return account_.ready(); } void signIn(); void signOut();
    bool waits(); int spared();     // waits: Twitch sends nothing but advertisements; spared: how often it went around them

private:
    void code(int number); TwitchAccount account_; std::set<std::string> hidden_; std::atomic<int> sign_{ 0 }; std::atomic<bool> fresh_{ false };       // hidden_: followed on Twitch, but not wanted here
    struct Level { int kind = 0, place = 0; std::string id, words, title; };       // kind: 0 a place, 1 a category, 2 a channel
    struct Token { std::string value, signature; int status = 0; };
    void work(int which); void push(int which, std::function<void()> job); void load(); void save(); void show(Level l, bool deeper); void list(Level l, int number, const std::string &after);
    std::string ask(const std::string &query, const std::string &variables, int &status, const std::atomic<bool> *stop = nullptr, bool named = true); Token token(const std::string &query, const std::string &variables, const char *what, const std::atomic<bool> *stop, double *length, bool named);       // named: with a name for this device
    int visit(const std::string &login, int kind, const std::atomic<bool> &stop, std::string &list); int past(const std::string &id, const std::atomic<bool> &stop, std::string &list, double *length = nullptr); void look(TubeItem item, double from, int film); void picture(); void listen(const std::string &login, const std::atomic<bool> &hush); std::string tongue();

    std::string folder_, device_; std::mutex m_; std::condition_variable cv_; std::thread threads_[5]; std::deque<std::function<void()>> jobs_[5]; std::atomic<bool> quit_{ false }; std::shared_ptr<std::atomic<bool>> hush_;      // 0 lists, 1 pictures, 2 what plays, 3 the chat (until hush_)
    int height_ = 2160, language_ = 0; bool own_ = false, talk_ = true; std::atomic<int> changes_{ 1 }, number_{ 0 }, film_{ 0 }, saidChanges_{ 1 };
    std::vector<Level> levels_; View view_; std::string after_; bool asking_ = false; std::deque<TubeItem> follows_, wanted_; std::map<std::string, std::string> files_; std::set<std::string> asked_; std::deque<std::pair<std::string, std::pair<double, double>>> seen_;
    State state_ = State::None; Reel reel_; std::shared_ptr<TwitchLive> live_; const Text *why_ = nullptr; std::string whyMore_, refusal_; TubeItem now_; std::deque<Said> said_; double told_ = 0; size_t saidLate_ = 0;
};

}  // namespace vey
