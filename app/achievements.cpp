#include "achievements.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../external/libretro/libretro.h"
#include "../external/tinygltf/json.hpp"
#include "media/net.h"
#include "retro.h"
extern "C" {
#include "rc_client.h"
#include "rc_consoles.h"
#include "rc_libretro.h"
}

namespace vey {

namespace {
std::string site() {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_RA")) return t;
#endif
    return "https://retroachievements.org";
}
constexpr const char *kAgent = "User-Agent: VeyAmux/0.4 rcheevos/12.5";
}  // namespace

// ---- the account

RaAccount::~RaAccount() { stop_ = true; if (thread_.joinable()) thread_.join(); }
void RaAccount::open(const std::string &file) {
    std::lock_guard l(m_); file_ = file; std::ifstream f(file); std::string u, t;
    if (std::getline(f, u) && std::getline(f, t) && !u.empty() && !t.empty()) { user_ = u; token_ = t; }
}
void RaAccount::save() {
    if (file_.empty()) return;
    if (token_.empty()) { unlink(file_.c_str()); return; }
    const std::string part = file_ + ".new"; unlink(part.c_str()); bool ok = false;
    if (const int fd = ::open(part.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600); fd >= 0) { ::close(fd); std::ofstream f(part); f << user_ << "\n" << token_ << "\n"; ok = bool(f.flush()); }
    if (!ok || std::rename(part.c_str(), file_.c_str()) != 0) logLine("achievements: the account could not be kept");
}
void RaAccount::signOut() { std::lock_guard l(m_); user_.clear(); token_.clear(); error_.clear(); save(); }
void RaAccount::signIn(const std::string &user, std::string password) {
    if (busy_ || user.empty() || password.empty()) return;
    if (thread_.joinable()) thread_.join();
    busy_ = true; { std::lock_guard l(m_); error_.clear(); }
    thread_ = std::thread([this, user, password = std::move(password)]() mutable {
        net::Request r; r.url = site() + "/dorequest.php"; r.post = true; r.body = "r=login2&u=" + net::escape(user) + "&p=" + net::escape(password); r.headers = { "Content-Type: application/x-www-form-urlencoded", kAgent }; r.stop = &stop_;
        const net::Reply a = net::fetch(r); for (std::string *s : { &password, &r.body }) { std::fill(s->begin(), s->end(), '\0'); s->clear(); }
        const auto j = nlohmann::json::parse(a.body, nullptr, false);
        const auto text = [&](const char *k) { if (!j.is_object()) return std::string(); const auto i = j.find(k); return i != j.end() && i->is_string() ? i->get<std::string>() : std::string(); };
        { std::lock_guard l(m_);
          if (const std::string t = text("Token"); !t.empty()) { user_ = text("User").empty() ? user : text("User"); token_ = t; save(); }
          else error_ = !text("Error").empty() ? text("Error") : a.error.empty() ? "retroachievements.org" : a.error; }
        busy_ = false;
    });
}

// ---- a game

uint32_t Achievements::consoleOf(const std::string &s) {
    static const std::map<std::string, uint32_t> ids = {
        { "nes", RC_CONSOLE_NINTENDO }, { "fds", RC_CONSOLE_FAMICOM_DISK_SYSTEM }, { "snes", RC_CONSOLE_SUPER_NINTENDO }, { "gb", RC_CONSOLE_GAMEBOY }, { "gbc", RC_CONSOLE_GAMEBOY_COLOR }, { "gba", RC_CONSOLE_GAMEBOY_ADVANCE },
        { "n64", RC_CONSOLE_NINTENDO_64 }, { "nds", RC_CONSOLE_NINTENDO_DS }, { "vb", RC_CONSOLE_VIRTUAL_BOY }, { "psp", RC_CONSOLE_PSP }, { "pokemini", RC_CONSOLE_POKEMON_MINI }, { "megadrive", RC_CONSOLE_MEGA_DRIVE },
        { "mastersystem", RC_CONSOLE_MASTER_SYSTEM }, { "gamegear", RC_CONSOLE_GAME_GEAR }, { "sg1000", RC_CONSOLE_SG1000 }, { "megacd", RC_CONSOLE_SEGA_CD }, { "32x", RC_CONSOLE_SEGA_32X }, { "saturn", RC_CONSOLE_SATURN },
        { "dreamcast", RC_CONSOLE_DREAMCAST }, { "psx", RC_CONSOLE_PLAYSTATION }, { "pcengine", RC_CONSOLE_PC_ENGINE }, { "supergrafx", RC_CONSOLE_PC_ENGINE }, { "pcenginecd", RC_CONSOLE_PC_ENGINE_CD }, { "pcfx", RC_CONSOLE_PCFX },
        { "neogeocd", RC_CONSOLE_NEO_GEO_CD }, { "ngp", RC_CONSOLE_NEOGEO_POCKET }, { "arcade", RC_CONSOLE_ARCADE }, { "wonderswan", RC_CONSOLE_WONDERSWAN }, { "supervision", RC_CONSOLE_SUPERVISION }, { "atari2600", RC_CONSOLE_ATARI_2600 },
        { "atari7800", RC_CONSOLE_ATARI_7800 }, { "atarilynx", RC_CONSOLE_ATARI_LYNX }, { "atarijaguar", RC_CONSOLE_ATARI_JAGUAR }, { "coleco", RC_CONSOLE_COLECOVISION }, { "intellivision", RC_CONSOLE_INTELLIVISION }, { "vectrex", RC_CONSOLE_VECTREX },
        { "odyssey2", RC_CONSOLE_MAGNAVOX_ODYSSEY2 }, { "msx", RC_CONSOLE_MSX }, { "amstradcpc", RC_CONSOLE_AMSTRAD_PC }, { "3do", RC_CONSOLE_3DO } };
    const auto i = ids.find(s); return i == ids.end() ? 0 : i->second;
}

namespace { rc_libretro_memory_regions_t regions; Achievements *now = nullptr; }     // (libretro runs one core at a time, and its memory callback has no user pointer)

struct AchievementsC {                                 // what rcheevos calls
    static Achievements &of(rc_client_t *c) { return *static_cast<Achievements *>(rc_client_get_userdata(c)); }
    static uint32_t RC_CCONV read(uint32_t at, uint8_t *to, uint32_t n, rc_client_t *) { return rc_libretro_memory_read(&regions, at, to, n); }
    static void RC_CCONV memory(uint32_t id, rc_libretro_core_memory_info_t *i) { i->data = static_cast<uint8_t *>(now->game_.memory(id)); i->size = now->game_.memorySize(id); }
    static void RC_CCONV call(const rc_api_request_t *r, rc_client_server_callback_t back, void *data, rc_client_t *c) {
        Achievements &a = of(c); { std::lock_guard l(a.m_); a.calls_.push_back({ r->url, r->post_data ? r->post_data : "", r->content_type ? r->content_type : "", reinterpret_cast<void *>(back), data }); } a.cv_.notify_all();
    }
    static void RC_CCONV log(const char *text, const rc_client_t *) { logLine("achievements: %s", text); }
    static void RC_CCONV event(const rc_client_event_t *e, rc_client_t *c) {
        const auto &say = of(c).game_.say;
        if (e->type == RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED && e->achievement) say(tr::raUnlocked, ": " + std::string(e->achievement->title) + " (" + std::to_string(e->achievement->points) + ")");
        else if (e->type == RC_CLIENT_EVENT_GAME_COMPLETED) say(tr::raAll, "");
        else if (e->type == RC_CLIENT_EVENT_SERVER_ERROR && e->server_error) logLine("achievements: the server: %s", e->server_error->error_message);
    }
    static void RC_CCONV loaded(int result, const char *error, rc_client_t *c, void *) {
        if (result != RC_OK) { logLine("achievements: none for this game (%s)", error ? error : rc_error_str(result)); return; }
        rc_client_user_game_summary_t s{}; rc_client_get_user_game_summary(c, &s); const rc_client_game_t *g = rc_client_get_game_info(c); logLine("achievements: %s, %u of %u", g ? g->title : "?", s.num_unlocked_achievements, s.num_core_achievements);
        if (s.num_core_achievements) of(c).game_.say(tr::raSoFar, ": " + std::to_string(s.num_unlocked_achievements) + " / " + std::to_string(s.num_core_achievements));
    }
    static void RC_CCONV signedIn(int result, const char *error, rc_client_t *c, void *) {
        const Achievements::Game &g = of(c).game_;
        if (result != RC_OK) { logLine("achievements: not signed in: %s", error ? error : rc_error_str(result)); if (result == RC_INVALID_CREDENTIALS || result == RC_EXPIRED_TOKEN) g.say(tr::raAgain, ""); return; }
        rc_client_begin_identify_and_load_game(c, Achievements::consoleOf(g.system), g.path.empty() ? nullptr : g.path.c_str(), g.data, g.size, loaded, nullptr);
    }
};

void Achievements::start(const Game &g) {
    stop(); const uint32_t console = consoleOf(g.system); if (g.user.empty() || g.token.empty() || !console || (g.path.empty() && !g.data)) return;
    game_ = g; now = this; regions = {}; rc_libretro_memory_init(&regions, g.map, AchievementsC::memory, console); client_ = rc_client_create(AchievementsC::read, AchievementsC::call); if (!client_) return;
    quit_ = false; thread_ = std::thread([this] { work(); }); rc_client_set_userdata(client_, this); rc_client_enable_logging(client_, RC_CLIENT_LOG_LEVEL_WARN, AchievementsC::log); rc_client_set_event_handler(client_, AchievementsC::event);
    rc_client_set_hardcore_enabled(client_, 0); rc_client_set_host(client_, site().c_str()); rc_client_begin_login_with_token(client_, g.user.c_str(), g.token.c_str(), AchievementsC::signedIn, nullptr);
}
void Achievements::work() {
    for (;;) {
        Call c; bool last;
        { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || !calls_.empty(); }); if (calls_.empty()) return; last = quit_; c = std::move(calls_.front()); calls_.pop_front(); }
        // (when the game is over, only what a player has earned is worth waiting for)
        if (last && c.post.find("r=awardachievement") == std::string::npos) continue;
        net::Request r; r.url = c.url; r.post = !c.post.empty(); r.body = c.post; r.seconds = last ? 8 : 20; r.headers = { kAgent }; if (r.post) r.headers.push_back("Content-Type: " + (c.type.empty() ? "application/x-www-form-urlencoded" : c.type));
        const net::Reply a = net::fetch(r); std::lock_guard l(m_); if (!quit_) answers_.push_back({ a.status ? a.status : int(RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR), a.body, c.back, c.data });
    }
}
void Achievements::answers() {
    for (;;) {
        Answer a; { std::lock_guard l(m_); if (answers_.empty()) return; a = std::move(answers_.front()); answers_.pop_front(); }
        rc_api_server_response_t r{}; r.body = a.body.c_str(); r.body_length = a.body.size(); r.http_status_code = a.status; reinterpret_cast<rc_client_server_callback_t>(a.back)(&r, a.data);
    }
}
void Achievements::frame() { if (client_) { answers(); rc_client_do_frame(client_); } }
void Achievements::idle() { if (client_) { answers(); rc_client_idle(client_); } }
void Achievements::reset() { if (client_) rc_client_reset(client_); }
void Achievements::saved(const std::string &state) {
    if (!client_ || !rc_client_is_game_loaded(client_)) return;
    std::vector<uint8_t> d(rc_client_progress_size(client_));
    if (!d.empty() && rc_client_serialize_progress_sized(client_, d.data(), d.size()) == RC_OK) std::ofstream(state + ".achievements", std::ios::binary).write(reinterpret_cast<const char *>(d.data()), std::streamsize(d.size()));
}
void Achievements::loaded(const std::string &state) {
    if (!client_ || !rc_client_is_game_loaded(client_)) return;
    std::ifstream f(state + ".achievements", std::ios::binary); const std::vector<uint8_t> d{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
    rc_client_deserialize_progress_sized(client_, d.empty() ? nullptr : d.data(), d.size());                         // (none: it starts over)
}
void Achievements::stop() {
    if (!client_) return;
    { std::lock_guard l(m_); quit_ = true; } cv_.notify_all(); if (thread_.joinable()) thread_.join();
    calls_.clear(); answers_.clear(); rc_client_unload_game(client_); rc_client_destroy(client_); client_ = nullptr; rc_libretro_memory_destroy(&regions); regions = {}; now = nullptr;
}

}  // namespace vey
