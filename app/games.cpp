#include "games.h"
#include "crt_looks.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>

#include <arpa/inet.h>
#include <csignal>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "../helper/protocol.h"
#include "retro.h"
#include "stb_image.h"

namespace vey {

Games::~Games() {
    { std::lock_guard l(m_); quit_ = true; }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void Games::push(Job job, bool first) {
    { std::lock_guard l(m_);
      if (first) jobs_.push_front(std::move(job)); else jobs_.push_back(std::move(job));
      if (!thread_.joinable()) thread_ = std::thread([this] { run(); }); }
    cv_.notify_one();
}
void Games::refresh() { { std::lock_guard l(m_); if (state_ != State::Ready) state_ = State::Looking; } push({ 3, "" }, true); push({ 0, "" }, true); }      // (the list first; then a helper that has just begun is told)
void Games::nexhen(bool on) { { std::lock_guard l(m_); nexhen_ = on; } push({ 3, "" }, true); }
bool Games::nexhenThere() { std::lock_guard l(m_); return nexhenThere_; }
void Games::start(const std::string &id, int way, bool panel) { { std::lock_guard l(m_); launch_ = Launch::Asked; why_.clear(); } push({ 2, id, way, panel }, true); }
void Games::want(const std::string &id) {
    { std::lock_guard l(m_);
      if (std::find(wanted_.begin(), wanted_.end(), id) != wanted_.end()) return;
      wanted_.push_back(id); }
    push({ 1, id }, false);
}
void Games::forget(const std::string &id) { std::lock_guard l(m_); wanted_.erase(std::remove(wanted_.begin(), wanted_.end(), id), wanted_.end()); }
Games::State Games::state() { std::lock_guard l(m_); return state_; }
std::vector<Game> Games::list() { std::lock_guard l(m_); return games_; }
Games::Launch Games::launch(std::string *why) { std::lock_guard l(m_); if (why) *why = why_; return launch_; }
bool Games::take(Picture &out) {
    std::lock_guard l(m_);
    if (pictures_.empty()) return false;
    out = std::move(pictures_.front());
    pictures_.pop_front();
    return true;
}

// one request, one answer: "OK <body bytes>" or "ERR <why>", then the body
bool Games::ask(const std::string &line, std::string &head, std::vector<uint8_t> *body) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    timeval tv{ 5, 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons(VEYD_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const std::string text = line + "\n";
    bool ok = connect(s, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0 && send(s, text.data(), text.size(), 0) == ssize_t(text.size());
    head.clear();
    for (char c = 0; ok && c != '\n';) { ok = recv(s, &c, 1, 0) == 1 && head.size() < 512; if (ok && c != '\n') head += c; }
    if (ok && body && head.compare(0, 3, "OK ") == 0) {
        const unsigned long n = std::strtoul(head.c_str() + 3, nullptr, 10);
        ok = n <= VEYD_MAX_BODY;
        if (ok) body->resize(n);
        for (size_t got = 0; ok && got < body->size();) { const ssize_t r = recv(s, body->data() + got, body->size() - got, 0); if (r <= 0) ok = false; else got += size_t(r); }
    }
    close(s);
    return ok;
}

// The console's ELF loader (elfldr, port 9021: part of the homebrew environment) starts what it is sent. The programs are ours,
// from the title's own folder. The connection stays open: the loader may take a closed one for a wish to stop.
bool sendToLoader(const std::string &path, const char *name, int *connection) {
    std::ifstream f(path, std::ios::binary);
    const std::vector<char> elf{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
    if (elf.size() < 64 || std::memcmp(elf.data(), "\177ELF", 4) != 0) { logLine("%s: %s is missing from VeyAmux' folder", name, path.c_str()); return false; }
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;
    timeval tv{ 5, 0 };
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{};
    a.sin_family = AF_INET; a.sin_port = htons(VEYD_LOADER_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = connect(s, reinterpret_cast<sockaddr *>(&a), sizeof(a)) == 0;
    if (!ok) logLine("%s: no ELF loader answers on port %d (%s)", name, VEYD_LOADER_PORT, std::strerror(errno));
    for (size_t at = 0; ok && at < elf.size();) { const ssize_t n = send(s, elf.data() + at, elf.size() - at, 0); if (n <= 0) ok = false; else at += size_t(n); }
    shutdown(s, SHUT_WR);
    if (ok && connection) *connection = s; else close(s);
    return ok;
}
bool Games::wake() {
    int s = -1;
    if (helper.empty() || !sendToLoader(helper, "helper", &s)) return false;
    std::string head;
    for (int i = 0; i < 20; ++i) {                     // up to 5 s until it answers
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        if (ask("HELLO", head, nullptr)) { close(s); logLine("helper: %s", head.c_str()); return true; }
    }
    close(s); logLine("helper: sent to the ELF loader, but it does not answer");
    return false;
}

std::vector<Game> parseGames(const std::string &text) {
    std::vector<Game> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string l = text.substr(at, end - at);
        std::vector<std::string> f(1); for (const char c : l) if (c == '\t') f.emplace_back(); else f.back() += c;
        if (f.size() >= 3 && f[0].size() == VEYD_TITLE) out.push_back({ f[0], f[1], uint32_t(std::strtoul(f[2].c_str(), nullptr, 10)), f.size() > 3 && f[3] == "app", f.size() > 4 ? std::strtoll(f[4].c_str(), nullptr, 10) : 0, f.size() > 5 ? std::strtoll(f[5].c_str(), nullptr, 10) : -1 });
        at = end + 1;
    }
    return out;
}

void Games::run() {
    std::signal(SIGPIPE, SIG_IGN);                     // (a helper that goes away must not take VeyAmux with it)
    for (;;) {
        Job job;
        { std::unique_lock l(m_);
          cv_.wait(l, [&] { return quit_ || !jobs_.empty(); });
          if (quit_) return;
          job = std::move(jobs_.front()); jobs_.pop_front(); }
        std::string head;
        std::vector<uint8_t> body;
        if (job.kind == 0) {
            if (ask("HELLO", head, nullptr) && head.find("veyamuxd " VEYD_VERSION) == std::string::npos) { logLine("helper: %s is an older one", head.c_str()); ask("STOP", head, nullptr); wake(); }
            const bool ok = (ask("LIST", head, &body) || (wake() && ask("LIST", head, &body))) && head.compare(0, 3, "OK ") == 0;
            std::vector<Game> games = parseGames(std::string(body.begin(), body.end()));
            std::lock_guard l(m_);
            state_ = ok ? State::Ready : State::NoHelper;
            int fast = 0, slow = 0; for (const Game &g : games) if (!veyd_ps4(g.id.c_str()) && g.screen >= 0) ++(g.only60() ? slow : fast);
            logLine("games: %s, %zu found; %d PS5 games ask for 120 Hz themselves, %d do not (VeyAmux does it for them)", ok ? "listed" : head.empty() ? "no helper" : head.c_str(), games.size(), fast, slow);
            if (ok) games_ = std::move(games);
        } else if (job.kind == 3) {
            bool on; { std::lock_guard l(m_); on = nexhen_; }
            const bool there = ask(on ? "NEXHEN AUTO" : "NEXHEN OFF", head, nullptr) && head == "OK 0 there";
            std::lock_guard l(m_); if (there && !nexhenThere_) logLine("nexHEN runs beside VeyAmux (%s)", on ? "minded" : "not minded"); nexhenThere_ = there;
        } else if (job.kind == 1) {
            if (job.id.compare(0, 5, "file:") == 0) {  // (a picture people put beside their own game)
                std::ifstream f(job.id.substr(5), std::ios::binary);
                body.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
                if (body.empty() || body.size() > VEYD_MAX_BODY) continue;
            } else if (!ask("ICON " + job.id, head, &body) || head.compare(0, 3, "OK ") != 0 || body.empty()) continue;
            int w = 0, h = 0, n = 0;
            uint8_t *px = stbi_load_from_memory(body.data(), int(body.size()), &w, &h, &n, 4);
            if (!px || w < 1 || h < 1) { stbi_image_free(px); continue; }
            Picture p{ job.id, kPicture, std::vector<uint8_t>(size_t(kPicture) * kPicture * 4) };
            // (a game's own picture is square and fills it; the ones people add keep their shape)
            const bool own = job.id.compare(0, 5, "file:") == 0;
            const int pw = own && w < h ? std::max(1, kPicture * w / h) : kPicture, ph = own && h < w ? std::max(1, kPicture * h / w) : kPicture, px0 = (kPicture - pw) / 2, py0 = own ? 0 : (kPicture - ph) / 2;
            for (int y = 0; y < ph; ++y) for (int x = 0; x < pw; ++x) std::memcpy(&p.rgba[size_t((y + py0) * kPicture + x + px0) * 4], px + (size_t(y * h / ph) * size_t(w) + size_t(x * w / pw)) * 4, 4);
            stbi_image_free(px);
            std::lock_guard l(m_);
            pictures_.push_back(std::move(p));
        } else {
            const bool answered = ask("LAUNCH " + job.id + (job.way == CrtLooks + 1 ? " FGS" : job.way == CrtLooks + 2 ? " SGS" : job.way > 1 ? " CRT" + std::to_string(job.way - 1) : job.way ? " FG" : "") + (job.way && job.panel ? "+" : ""), head, nullptr);
            std::lock_guard l(m_);
            launch_ = answered && head.compare(0, 2, "OK") == 0 ? Launch::Accepted : Launch::Refused;
            why_ = answered && head.size() > 4 ? head.substr(4) : "";
        }
    }
}

}  // namespace vey
