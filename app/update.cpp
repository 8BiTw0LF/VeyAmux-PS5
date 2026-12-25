#include "update.h"

#include <chrono>
#include <cstdio>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "../installer/progress.h"
#include "games.h"
#include "retro.h"

namespace vey {

Updater::~Updater() { quit_ = true; if (thread_.joinable()) thread_.join(); }
Updater::State Updater::state() { std::lock_guard l(m_); return state_; }
bool Updater::busy() { const int s = state().stage; return s >= VEYU_CHECKING && s < VEYU_NEWEST; }

void Updater::start(bool tests) {
    if (running_) return;
    if (thread_.joinable()) thread_.join();
    { std::lock_guard l(m_); state_ = {}; state_.stage = VEYU_CHECKING; }
    running_ = true; thread_ = std::thread([this, tests] { run(tests); running_ = false; });
}

bool Updater::ask(bool tests, State &out) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    timeval tv{ 3, 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(VEYU_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const std::string line = tests ? "FOLLOW 1\n" : "FOLLOW 0\n";
    char text[160]; size_t n = 0;
    if (connect(s, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0 && send(s, line.data(), line.size(), 0) == ssize_t(line.size()))
        while (n + 1 < sizeof(text) && recv(s, text + n, 1, 0) == 1 && text[n] != '\n') ++n;
    text[n] = 0; close(s);
    char version[48] = "";
    if (std::sscanf(text, "%d %d %d %47s", &out.stage, &out.percent, &out.reason, version) != 4) return false;
    out.version = version[0] == '-' ? "" : version;
    return out.stage >= VEYU_CHECKING && out.stage <= VEYU_FAILED;
}

void Updater::run(bool tests) {
    const auto fail = [&](int reason, const char *why) { logLine("update: %s", why); std::lock_guard l(m_); state_.stage = VEYU_FAILED; state_.reason = reason; };
    logLine("update: asked for%s", tests ? ", test versions too" : "");
    State now;
    if (!ask(tests, now) && !sendToLoader(installer, "update")) { fail(VEYU_NO_LOADER, "the installer could not be started"); return; }
    int silent = 0, last = -1;
    while (!quit_) {
        if (ask(tests, now)) {
            silent = 0;
            { std::lock_guard l(m_); state_ = now; }
            if (now.stage != last) { logLine("update: step %d (%s, %d)", now.stage, now.version.c_str(), now.reason); last = now.stage; }
            if (now.stage >= VEYU_READY) return;       // (ready: VeyAmux closes; or it is over)
        } else if (++silent > 40) { fail(VEYU_OTHER, "the installer does not answer"); return; }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}

}  // namespace vey
