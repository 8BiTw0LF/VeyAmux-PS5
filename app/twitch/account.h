// Signing in to Twitch: Twitch's own way for televisions (a code at twitch.tv/activate, also as a QR code), and then who the person follows, read from
// Twitch's official interface. Nothing else is asked for. The keys lie in one file only VeyAmux reads, go in headers and are never logged.
// VeyAmux is registered at Twitch as a public program: its number is no secret (another one can lie in twitch/client.txt).
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "../tube/tube.h"

namespace vey {

class TwitchAccount {
public:
    struct Code { std::string shown, address, link, secret; double every = 5, lasts = 1800; };       // address: as people type it; link: with the code in it
    enum class Answer { Wait, Slower, In, Over };
    void open(const std::string &folder);
    bool ready(); bool in();                           // ready: there is a number to sign in with
    bool begin(Code &out, const std::atomic<bool> &stop); Answer ask(const Code &code, const std::atomic<bool> &stop); void out(const std::atomic<bool> &stop);
    bool followed(std::vector<TubeItem> &all, const std::atomic<bool> &stop, bool fresh);       // false: not signed in, or it could not be had
    bool follows(const std::string &login);

private:
    std::string access(const std::atomic<bool> &stop, bool anew); bool take(const std::string &answer); void save();
    std::mutex m_, one_; std::string file_, id_, access_, refresh_, user_; double until_ = 0, listed_ = 0; std::vector<TubeItem> follows_;      // one_: a refresh key works only once
};

}  // namespace vey
