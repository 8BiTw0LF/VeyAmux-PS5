// RetroAchievements in the retro games (rcheevos, external/rcheevos, MIT), as in VeyAmux for Linux (src/Achievements.cpp): the game is known by its
// hash, its achievements are fetched, the game's memory is looked at after every picture, and an unlock is sent and shown. Softcore: saved states
// stay usable. Everything but the calls to the server happens on the core's thread; only the token of the account is kept, never the password.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "strings.h"

struct rc_client_t; struct retro_memory_map;

namespace vey {

class RaAccount {                                      // who is signed in; the program's own thread
public:
    ~RaAccount();
    void open(const std::string &file);                // where it is kept (for VeyAmux only)
    std::string user() const { std::lock_guard l(m_); return user_; }
    std::string token() const { std::lock_guard l(m_); return token_; }
    void signIn(const std::string &user, std::string password);
    void signOut();
    bool busy() const { return busy_; }
    std::string error() const { std::lock_guard l(m_); return error_; }              // why the last try did not work ("": it did)
private:
    void save();
    mutable std::mutex m_; std::string file_, user_, token_, error_; std::atomic<bool> busy_{ false }, stop_{ false }; std::thread thread_;
};

class Achievements {
public:
    using Say = std::function<void(const Text &, const std::string &)>;
    struct Game { std::string user, token, system, path; const uint8_t *data = nullptr; size_t size = 0; const retro_memory_map *map = nullptr; std::function<void *(unsigned)> memory; std::function<size_t(unsigned)> memorySize; Say say; };
    ~Achievements() { stop(); }
    void start(const Game &g);                         // nothing happens without an account, or for a console it does not know
    void frame(); void idle(); void reset();           // after each picture; while it pauses
    void saved(const std::string &state); void loaded(const std::string &state);     // the progress lies beside the state
    void stop();                                       // what is on its way to the server is still sent
    static uint32_t consoleOf(const std::string &system);

private:
    struct Call { std::string url, post, type; void *back, *data; };
    struct Answer { int status; std::string body; void *back, *data; };
    void answers(); void work();
    rc_client_t *client_ = nullptr; Game game_;
    std::mutex m_; std::condition_variable cv_; std::deque<Call> calls_; std::deque<Answer> answers_; std::thread thread_; bool quit_ = false;
    friend struct AchievementsC;
};

}  // namespace vey
