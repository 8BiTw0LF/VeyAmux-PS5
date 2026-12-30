#include "twitch.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <random>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../external/tinygltf/json.hpp"
#include "../retro.h"

namespace vey {

using J = nlohmann::json;
namespace {
constexpr const char *kClient = "kimne78kx3ncx6brgo4mv6wki5h1ko";      // Twitch's own page, as everybody's browser says it
constexpr const char *kAgent = "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64; rv:150.0) Gecko/20100101 Firefox/150.0";
#define PICTURE "(width: 440, height: 248)"
#define STREAM "id title viewersCount previewImageURL" PICTURE " game { name displayName }"
#define VIDEO "edges { node { id title lengthSeconds viewCount previewThumbnailURL" PICTURE " publishedAt game { name displayName } } }"

std::string outside(const char *name, const char *own) {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv(name)) return t;
#else
    (void)name;
#endif
    return own;
}
std::string gql() { return outside("VEYAMUX_TWITCH", "https://gql.twitch.tv") + "/gql"; }
std::string usher() { return outside("VEYAMUX_TWITCH", "https://usher.ttvnw.net"); }
std::string chatServer() { return outside("VEYAMUX_TWITCH_CHAT", "https://irc.chat.twitch.tv:6697"); }
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string text(const J &j) { return j.dump(-1, ' ', false, J::error_handler_t::replace); }
const J &at(const J &j, const char *key) { static const J none; if (!j.is_object()) return none; const auto i = j.find(key); return i == j.end() ? none : *i; }
std::string str(const J &j, const char *key) { const J &v = at(j, key); return v.is_string() ? v.get<std::string>() : ""; }
double num(const J &j, const char *key) { const J &v = at(j, key); return v.is_number() ? v.get<double>() : 0; }
uint32_t chance() { static std::mt19937 r([] { uint32_t s = 0; std::ifstream f("/dev/urandom", std::ios::binary); f.read(reinterpret_cast<char *>(&s), sizeof(s)); return s ^ uint32_t(std::time(nullptr)); }()); static std::mutex m; std::lock_guard l(m); return uint32_t(r()); }
std::string hash(const std::string &s) { uint64_t h = 14695981039346656037ull; for (const char c : s) h = (h ^ uint8_t(c)) * 1099511628211ull; char t[17]; std::snprintf(t, sizeof(t), "%016llx", static_cast<unsigned long long>(h)); return t; }
bool put(const std::string &file, const std::string &text) { const std::string part = file + ".new"; { std::ofstream f(part, std::ios::binary); f << text; if (!f.flush()) return false; } return std::rename(part.c_str(), file.c_str()) == 0; }
std::string plain(const std::string &login) { std::string s; for (const char c : login) if (std::isalnum(uint8_t(c)) || c == '_') s += char(std::tolower(uint8_t(c))); return s; }
std::string many(double n) { char t[24]; if (n >= 1e6) std::snprintf(t, sizeof(t), "%.1fM", n / 1e6); else if (n >= 1e4) std::snprintf(t, sizeof(t), "%.0fK", n / 1e3); else if (n >= 1e3) std::snprintf(t, sizeof(t), "%.1fK", n / 1e3); else std::snprintf(t, sizeof(t), "%.0f", n); return t; }
std::string clock(double seconds) { const int s = int(seconds); char t[24]; if (s >= 3600) std::snprintf(t, sizeof(t), "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else std::snprintf(t, sizeof(t), "%d:%02d", s / 60, s % 60); return t; }
std::string game(const J &j) { const J &g = at(j, "game"); const std::string s = str(g, "displayName"); return s.empty() ? str(g, "name") : s; }
std::string with(std::string a, const std::string &b) { return b.empty() ? a : a.empty() ? b : a + " · " + b; }

TubeItem liveItem(const J &s, const J &who) {
    TubeItem v; v.list = "live"; v.live = true; v.id = v.channelId = plain(str(who, "login")); v.channel = str(who, "displayName"); if (v.channel.empty()) v.channel = v.id; v.title = str(s, "title"); if (v.title.empty()) v.title = v.channel;
    v.detail = with(game(s), many(num(s, "viewersCount"))); v.picture = str(s, "previewImageURL"); if (!v.picture.empty()) v.picture += (v.picture.find('?') == std::string::npos ? "?t=" : "&t=") + std::to_string(std::time(nullptr) / 300); return v;       // (the same address shows another picture every few minutes)
}
TubeItem channelItem(const J &u) { TubeItem v; v.kind = TubeItem::Channel; v.id = v.channelId = plain(str(u, "login")); v.title = v.channel = str(u, "displayName"); if (v.title.empty()) v.title = v.channel = v.id; v.picture = str(u, "profileImageURL"); return v; }
TubeItem videoItem(const J &n, const TubeItem &who) {
    TubeItem v; v.list = "video"; v.id = str(n, "id"); v.title = str(n, "title"); v.channel = who.title; v.channelId = who.id; v.badge = clock(num(n, "lengthSeconds")); v.detail = with(game(n), str(n, "publishedAt").substr(0, 10)); v.picture = str(n, "previewThumbnailURL");
    if (v.picture.find("/_404/") != std::string::npos) v.picture = "https://static-cdn.jtvnw.net/previews-ttv/live_user_" + who.id + "-440x248.jpg";
    return v;                                          // (it is being recorded right now)
}
TubeItem clipItem(const J &n, const TubeItem &who) { TubeItem v; v.list = "clip"; v.id = str(n, "slug"); v.title = str(n, "title"); v.channel = who.title; v.channelId = who.id; v.badge = clock(num(n, "durationSeconds")); v.detail = with(game(n), many(num(n, "viewCount"))); v.picture = str(n, "thumbnailURL"); return v; }
TubeItem categoryItem(const J &n) { TubeItem v; v.kind = TubeItem::List; v.upright = true; v.id = str(n, "name"); v.title = str(n, "displayName"); if (v.title.empty()) v.title = v.id; v.detail = many(num(n, "viewersCount")); v.picture = str(n, "boxArtURL"); return v; }
template <class F> void each(const J &connection, F f) { const J &e = at(connection, "edges"); if (e.is_array()) for (const J &x : e) if (const J &n = at(x, "node"); n.is_object()) f(n); }
std::string cursor(const J &connection) { const J &e = at(connection, "edges"); return e.is_array() && !e.empty() ? str(e.back(), "cursor") : ""; }

// A past broadcast. What is sewn into it goes, its muted parts are asked for where they lie, and one that is still being made ends where it is now
class Past : public Hls {
public:
    using Hls::Hls;

protected:
    void weed(std::string &t) override {
        std::string out, held; bool drop = false; for (size_t from = 0; from < t.size();) {
            const size_t end = std::min(t.find('\n', from), t.size()); std::string l = t.substr(from, end - from); from = end + 1; while (!l.empty() && l.back() == '\r') l.pop_back();
            if (l.compare(0, 8, "#EXTINF:") == 0) { const size_t c = l.find(','); const std::string title = c == std::string::npos ? "" : l.substr(c + 1); drop = !title.empty() && title != "live"; held = l; continue; }
            if (!l.empty() && l[0] != '#') { if (const size_t m = l.find("-unmuted"); m != std::string::npos) l.replace(m, 8, "-muted"); if (!drop) out += held + "\n" + l + "\n"; held.clear(); drop = false; continue; }
            out += l + "\n";
        }
        if (out.find("#EXT-X-ENDLIST") == std::string::npos) out += "#EXT-X-ENDLIST\n";
        t = out;
    }
};
}  // namespace

// ---- the chat

bool twitch::heard(const std::string &whole, std::deque<Said> &all, std::string &answer) {
    std::string l = whole, tags; if (!l.empty() && l[0] == '@') { const size_t e = l.find(' '); if (e == std::string::npos) return false; tags = l.substr(1, e - 1); l.erase(0, e + 1); }
    const auto tag = [&](const char *key) -> std::string { const std::string k = std::string(key) + "="; for (size_t p = 0; p < tags.size();) { const size_t e = std::min(tags.find(';', p), tags.size()); if (tags.compare(p, k.size(), k) == 0) return tags.substr(p + k.size(), e - p - k.size()); p = e + 1; } return {}; };
    std::string who; if (!l.empty() && l[0] == ':') { const size_t e = l.find(' '); if (e == std::string::npos) return false; who = l.substr(1, std::min(e, l.find('!')) - 1); l.erase(0, e + 1); }
    const std::string what = l.substr(0, l.find(' ')); const size_t c = l.find(" :"); std::string said = c == std::string::npos ? "" : l.substr(c + 2);
    if (what == "PING") { answer = "PONG :" + (said.empty() ? "tmi.twitch.tv" : said) + "\r\n"; return false; }
    if (what == "CLEARCHAT") { const size_t n = all.size(); if (said.empty()) all.clear(); else all.erase(std::remove_if(all.begin(), all.end(), [&](const Said &s) { return s.who == said; }), all.end()); return all.size() != n; }
    if (what == "CLEARMSG") { const std::string id = tag("target-msg-id"); const size_t n = all.size(); all.erase(std::remove_if(all.begin(), all.end(), [&](const Said &s) { return s.id == id; }), all.end()); return all.size() != n; }
    if (what != "PRIVMSG" || said.empty()) return false;
    if (said.compare(0, 8, "\x01" "ACTION ") == 0) said.erase(0, 8);
    Said s; s.id = tag("id"); s.who = who; s.name = tag("display-name"); if (s.name.empty()) s.name = who;
    for (std::string *t : { &said, &s.name }) {            // only what the letters here can write
        std::string out; for (size_t i = 0; i < t->size();) { const uint8_t b = uint8_t((*t)[i]); const size_t n = b < 0x80 ? 1 : b < 0xc0 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4; const uint32_t two = n == 2 && i + 1 < t->size() ? uint32_t(b & 31) << 6 | (uint8_t((*t)[i + 1]) & 63) : 0; if ((n == 1 && b >= 32 && b < 127) || (two >= 0xa0 && two < 0x530)) out.append(*t, i, n); else if (n == 3 && t->compare(i, 2, "\xe2\x80") == 0 && i + 2 < t->size() && uint8_t((*t)[i + 2]) >= 0x93) out.append(*t, i, n); i += n; }
        for (size_t two; (two = out.find("  ")) != std::string::npos;) out.erase(two, 1);
        while (!out.empty() && out.back() == ' ') out.pop_back();
        *t = out;
    }
    if (s.name.empty()) s.name = who;
    if (said.empty()) return false;
    if (said.size() > 300) { size_t n = 300; while (n && (uint8_t(said[n]) & 0xc0) == 0x80) --n; said = said.substr(0, n) + "..."; }
    s.text = said; static const uint32_t own[] = { 0xff6b6b, 0x5fa8ff, 0x59d98e, 0xffb454, 0xc58bff, 0xff8ad1, 0x4fd6d6, 0xd8d85a }; const std::string color = tag("color"); uint32_t h = 0; for (const char x : who) h = h * 31 + uint8_t(x);
    s.color = color.size() == 7 ? uint32_t(std::strtoul(color.c_str() + 1, nullptr, 16)) : own[h % 8]; const uint32_t r = s.color >> 16 & 255, g = s.color >> 8 & 255, b = s.color & 255; if (r * 3 + g * 6 + b < 1200) s.color = (r + 255) / 2 << 16 | (g + 255) / 2 << 8 | (b + 255) / 2;      // (dark names are lit up: they stand on dark)
    all.push_back(s); while (all.size() > 400) all.pop_front(); return true;
}
void Twitch::listen(const std::string &login, const std::atomic<bool> &hush) {
    net::Talk talk; std::string have; double wait = 1;
    while (!hush) {
        have.clear(); const double from = clockNow();
        if (talk.open(chatServer(), &hush) && talk.say("CAP REQ :twitch.tv/tags twitch.tv/commands\r\nNICK justinfan" + std::to_string(10000 + chance() % 80000) + "\r\nJOIN #" + login + "\r\n")) {
            for (double last = clockNow(); !hush && clockNow() - last < 330;) {                  // (it asks for a sign of life every five minutes)
                const int n = talk.hear(have); if (n < 0) break; if (n) last = clockNow(); else std::this_thread::sleep_for(std::chrono::milliseconds(60));
                bool gone = false; for (size_t e; !gone && (e = have.find('\n')) != std::string::npos;) { std::string l = have.substr(0, e), answer; have.erase(0, e + 1); while (!l.empty() && l.back() == '\r') l.pop_back(); { std::lock_guard g(m_); if (hush) break; if (twitch::heard(l, said_, answer)) { if (!said_.empty() && said_.back().at == 0) said_.back().at = clockNow(); ++saidChanges_; } } gone = l.find(" RECONNECT") != std::string::npos && l[0] == ':' && l.find(" PRIVMSG ") == std::string::npos; if (!answer.empty()) gone |= !talk.say(answer); }
                if (gone || have.size() > 65536) break;
            }
        }
        talk.close(); wait = clockNow() - from > 60 ? 1 : std::min(wait * 2, 30.); for (const double to = clockNow() + wait; !hush && clockNow() < to;) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
bool Twitch::chat(std::deque<Said> &out, int &seen) {
    std::lock_guard l(m_); const double until = clockNow() - (live_ ? std::max(0., live_->behind() - 5) : 0); size_t late = 0; while (late < said_.size() && said_[said_.size() - 1 - late].at > until) ++late;      // (Twitch's own page is some five seconds behind as well)
    if (seen == saidChanges_ && late == saidLate_) return false;
    seen = saidChanges_; saidLate_ = late; out.assign(said_.begin(), said_.end() - std::ptrdiff_t(late)); return true;
}

// ---- threads, and what is kept

Twitch::~Twitch() { stop(); quit_ = true; ++film_; { std::lock_guard l(m_); } cv_.notify_all(); for (std::thread &t : threads_) if (t.joinable()) t.join(); }
void Twitch::push(int which, std::function<void()> job) { { std::lock_guard l(m_); jobs_[which].push_back(std::move(job)); if (!threads_[which].joinable()) threads_[which] = std::thread([this, which] { work(which); }); } cv_.notify_all(); }
void Twitch::work(int which) { for (;;) { std::function<void()> job; { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || !jobs_[which].empty(); }); if (quit_) return; job = std::move(jobs_[which].front()); jobs_[which].pop_front(); } job(); } }

void Twitch::load() {                                      // (m_ held)
    std::ifstream f(folder_ + "/twitch.json"); const J j = J::parse(f, nullptr, false); follows_.clear(); seen_.clear();
    if (const J &a = at(j, "follows"); a.is_array()) for (const J &x : a) if (const std::string id = plain(str(x, "id")); !id.empty()) { TubeItem v; v.kind = TubeItem::Channel; v.id = v.channelId = id; v.title = v.channel = str(x, "name"); follows_.push_back(v); }
    hidden_.clear(); if (const J &a = at(j, "hidden"); a.is_array()) for (const J &x : a) if (x.is_string()) hidden_.insert(plain(x.get<std::string>()));
    if (const J &a = at(j, "seen"); a.is_array()) for (const J &x : a) if (const std::string id = str(x, "id"); !id.empty()) seen_.push_back({ id, { num(x, "at"), num(x, "length") } });
    const std::string dir = folder_ + "/pictures"; std::vector<std::pair<time_t, std::string>> all; if (DIR *d = opendir(dir.c_str())) { while (const dirent *e = readdir(d)) { struct stat st{}; const std::string p = dir + "/" + e->d_name; if (e->d_name[0] != '.' && stat(p.c_str(), &st) == 0) all.push_back({ st.st_mtime, p }); } closedir(d); }
    if (all.size() > 900) { std::sort(all.begin(), all.end()); for (size_t i = 0; i < all.size() - 500; ++i) unlink(all[i].second.c_str()); }
}
void Twitch::save() {                                      // (m_ held)
    J f = J::array(), s = J::array(); for (const TubeItem &x : follows_) f.push_back({ { "id", x.id }, { "name", x.title } }); while (seen_.size() > 200) seen_.pop_back(); for (const auto &x : seen_) s.push_back({ { "id", x.first }, { "at", x.second.first }, { "length", x.second.second } });
    if (!put(folder_ + "/twitch.json", text(J{ { "follows", f }, { "hidden", hidden_ }, { "seen", s } }))) logLine("twitch: the list of channels could not be kept");
}
void Twitch::open(const std::string &folder) {
    bool fresh; { std::lock_guard l(m_); fresh = folder_ != folder; if (fresh) { folder_ = folder; for (const std::string &d : { folder.substr(0, folder.rfind('/')), folder, folder + "/pictures" }) mkdir(d.c_str(), 0777); load(); account_.open(folder); for (int i = 0; i < 32; ++i) device_ += "abcdefghijklmnopqrstuvwxyz0123456789"[chance() % 36]; } }
    if (fresh || levels_.empty()) go(LiveNow);
}
void Twitch::wants(int height, bool own, bool chat, int language) { std::lock_guard l(m_); height_ = height; own_ = own; talk_ = chat; language_ = language; }
void Twitch::line(const TubeItem &i) {
    if (i.channelId.empty()) return;
    const bool theirs = account_.follows(i.channelId); std::lock_guard l(m_); const auto f = std::find_if(follows_.begin(), follows_.end(), [&](const TubeItem &x) { return x.id == i.channelId; });
    if (f != follows_.end() || (theirs && !hidden_.count(i.channelId))) { if (f != follows_.end()) follows_.erase(f); if (theirs) hidden_.insert(i.channelId); }      // (Twitch lets no program change who is followed there: it is only gone here)
    else if (hidden_.erase(i.channelId) && theirs) {}
    else if (follows_.size() < 100) { TubeItem v; v.kind = TubeItem::Channel; v.id = v.channelId = i.channelId; v.title = v.channel = i.channel; follows_.push_front(v); }
    save();
}
bool Twitch::inLine(const TubeItem &i) { const bool theirs = account_.follows(i.channelId); std::lock_guard l(m_); return (theirs && !hidden_.count(i.channelId)) || std::any_of(follows_.begin(), follows_.end(), [&](const TubeItem &x) { return x.id == i.channelId; }); }

// ---- signing in

void Twitch::signIn() { const int number = ++sign_; ++number_; { std::lock_guard l(m_); ++changes_; view_.rows.clear(); view_.busy = true; view_.message = nullptr; view_.code.clear(); ++view_.number; } push(4, [this, number] { code(number); }); }
void Twitch::signOut() { ++sign_; { std::lock_guard l(m_); hidden_.clear(); save(); } push(4, [this] { account_.out(quit_); std::lock_guard l(m_); ++changes_; }); go(Followed); }
void Twitch::code(int number) {
    const auto over = [&](const Text *t) { std::lock_guard l(m_); if (number != sign_) return; ++changes_; view_.busy = false; view_.code.clear(); view_.message = t; };
    TwitchAccount::Code c; if (number != sign_) return;
    if (!account_.begin(c, quit_)) { over(&tr::twitchAway); return; }
    { std::lock_guard l(m_); if (number != sign_) return; ++changes_; view_.busy = false; view_.code = c.shown; view_.address = c.address; view_.link = c.link; }
    for (const double until = clockNow() + c.lasts; clockNow() < until;) {
        for (double w = 0; w < c.every; w += .1) { if (number != sign_ || quit_) return; std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
        const TwitchAccount::Answer a = account_.ask(c, quit_); if (a == TwitchAccount::Answer::Slower) c.every += 5; if (a == TwitchAccount::Answer::Over) break;
        if (a != TwitchAccount::Answer::In) continue;
        { std::lock_guard l(m_); ++changes_; if (number == sign_) view_.code.clear(); } if (number == sign_) go(Followed); return;
    }
    over(&tr::mediaFailed);
}

// ---- asking

std::string Twitch::ask(const std::string &query, const std::string &variables, int &status, const std::atomic<bool> *stop, bool named) {
    net::Request r; r.url = gql(); r.post = true; r.seconds = 15; r.stop = stop ? stop : &quit_; r.body = "{\"query\":" + text(query) + ",\"variables\":" + variables + "}"; r.headers = { std::string("Client-Id: ") + kClient, "Content-Type: application/json", kAgent }; if (named) r.headers.push_back("X-Device-Id: " + device_);
    const net::Reply a = net::fetch(r); status = a.status; const J j = a.ok() ? J::parse(a.body, nullptr, false) : J(); const J &d = at(j, "data");
    if (const J &e = at(j, "errors"); e.is_array() && !e.empty()) logLine("twitch: %s", str(e[0], "message").substr(0, 160).c_str()); else if (!a.ok()) logLine("twitch: its answer was %d", a.status);
    if (d.is_object()) return text(d);
    if (status == 200) status = 0;
    return {};
}
Twitch::Token Twitch::token(const std::string &query, const std::string &variables, const char *what, const std::atomic<bool> *stop, double *length, bool named) {
    Token t; const J j = J::parse(ask(query, variables, t.status, stop, named), nullptr, false); const J &k = at(j, what); t.value = str(k, "value"); t.signature = str(k, "signature"); if (t.status == 200 && t.value.empty()) t.status = 404; if (length) *length = num(at(j, "video"), "lengthSeconds"); return t;
}
// The first list of a new visit. The key has to be part of the address here (Twitch takes it no other way): so no address of this kind is ever logged.
// Asked as a page elsewhere (embed), and without a name for this device, Twitch begins with advertisements the least often (measured by Purple AdBlock)
int Twitch::visit(const std::string &login, int kind, const std::atomic<bool> &stop, std::string &list) {
    if (kind == TwitchLive::Recording) {
        int status = 0; const J j = J::parse(ask("query Recording($login: String!) { user(login: $login) { stream { archiveVideo { id status } } } }", text(J{ { "login", login } }), status, &stop, false), nullptr, false); const J &v = at(at(at(j, "user"), "stream"), "archiveVideo");
        if (str(v, "status") != "RECORDING") { if (!stop) logLine("twitch: this broadcast is not recorded"); return status == 200 ? 404 : status; }
        return past(str(v, "id"), stop, list);
    }
    static const struct { const char *player, *platform; } as[TwitchLive::Kinds] = { { "embed", "web" }, { "", "" }, { "site", "android" }, { "popout", "web" }, { "autoplay", "android" } };
    const Token t = token("query PlaybackAccessToken($login: String!, $playerType: String!, $platform: String!) { streamPlaybackAccessToken(channelName: $login, params: {platform: $platform, playerBackend: \"mediaplayer\", playerType: $playerType}) { value signature } }",
        text(J{ { "login", login }, { "playerType", as[kind].player }, { "platform", as[kind].platform } }), "streamPlaybackAccessToken", &stop, nullptr, kind != TwitchLive::Embed); if (t.status != 200) return t.status;
    net::Request r; r.stop = &stop; r.headers = { kAgent }; r.seconds = 12;
    r.url = usher() + "/api/channel/hls/" + login + ".m3u8?allow_source=true&p=" + std::to_string(chance() % 9999999) + "&platform=" + as[kind].platform + "&player_backend=mediaplayer&playlist_include_framerate=true&sig=" + t.signature + "&supported_codecs=avc1&token=" + net::escape(t.value);
    const net::Reply a = net::fetch(r); if (a.ok()) list = a.body; else { logLine("twitch: no broadcast (%d)", a.status); std::lock_guard l(m_); refusal_ = a.body; } return a.status;
}
// The first list of what was recorded. Some get lists from a server that sews advertisements into these too ("/v1/vod/"): then the plain files of the
// same recording are taken, which lie beside its small pictures (found by Helli24/TwitchAdSolutions). Without them there is nothing to play
int Twitch::past(const std::string &id, const std::atomic<bool> &stop, std::string &list, double *length) {
    const Token t = token("query VodPlaybackAccessToken($id: ID!) { video(id: $id) { lengthSeconds } videoPlaybackAccessToken(id: $id, params: {platform: \"web\", playerBackend: \"mediaplayer\", playerType: \"site\"}) { value signature } }", text(J{ { "id", id } }), "videoPlaybackAccessToken", &stop, length, false); if (t.status != 200) return t.status;
    net::Request q; q.stop = &stop; q.headers = { kAgent }; q.seconds = 12; q.url = usher() + "/vod/" + net::escape(id) + ".m3u8?allow_source=true&platform=web&player_backend=mediaplayer&playlist_include_framerate=true&sig=" + t.signature + "&supported_codecs=avc1&token=" + net::escape(t.value);
    const net::Reply a = net::fetch(q); if (!a.ok()) { logLine("twitch: no recording (%d)", a.status); std::lock_guard l(m_); refusal_ = a.body; return a.status; }
    list = a.body; if (list.find("/v1/vod/") == std::string::npos) return 200;
    int status = 0; const J j = J::parse(ask("query Pictures($id: ID!) { video(id: $id) { seekPreviewsURL } }", text(J{ { "id", id } }), status, &stop, false), nullptr, false); const std::string beside = str(at(j, "video"), "seekPreviewsURL"); const size_t end = beside.find("/storyboards/"); std::string out = "#EXTM3U\n", info; int found = 0;
    for (size_t from = 0; end != std::string::npos && from < list.size();) {
        const size_t e = std::min(list.find('\n', from), list.size()); std::string l = list.substr(from, e - from); from = e + 1; if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.compare(0, 18, "#EXT-X-STREAM-INF:") == 0) { info = l; continue; }
        if (l.empty() || l[0] == '#') continue;
        if (l.find("/v1/vod/") == std::string::npos) { out += info + "\n" + l + "\n"; ++found; continue; }
        const size_t k = info.find("STABLE-VARIANT-ID=\""); std::string name = k == std::string::npos ? "" : info.substr(k + 19, info.find('"', k + 19) - k - 19); if (name.empty() || name.find('/') != std::string::npos) continue;
        if (info.find("IVS-VARIANT-SOURCE=\"source\"") != std::string::npos) { net::Request r; r.stop = &stop; r.headers = { kAgent }; r.url = beside.substr(0, end) + "/" + name + "/index-dvr.m3u8"; if (!net::fetch(r).ok()) name = "chunked"; }      // (the best one often lies under this name)
        out += info + "\n" + beside.substr(0, end) + "/" + name + "/index-dvr.m3u8\n"; ++found;
    }
    logLine("twitch: advertisements are sewn into this recording; %d plain ones", found); if (!found) return 404;
    list = out; return 200;
}
std::string Twitch::tongue() { static const char *const all[8] = { "EN", "DA", "DE", "ES", "FR", "SV", "NO", "RU" }; std::lock_guard l(m_); return own_ ? std::string(", options: {broadcasterLanguages: [") + all[language_ & 7] + "]}" : ""; }

// ---- the lists

bool Twitch::view(View &out, int &seen) { std::lock_guard l(m_); if (seen == changes_) return false; seen = changes_; out = view_; out.signedIn = account_.in(); if (!levels_.empty()) out.title = levels_.back().title; return true; }
void Twitch::show(Level l, bool deeper) {
    const int number = ++number_; { std::lock_guard g(m_); ++changes_; if (!deeper) levels_.clear(); levels_.push_back(l); view_.rows.clear(); view_.message = nullptr; view_.busy = true; ++view_.number; after_.clear(); asking_ = false; wanted_.clear(); } push(0, [this, l, number] { if (number == number_) list(l, number, ""); });
}
void Twitch::go(int place, const std::string &words) { ++sign_; { std::lock_guard l(m_); view_.code.clear(); } show({ 0, place, "", words, words }, false); }
void Twitch::enter(const TubeItem &i) { if (i.kind != TubeItem::Video) show({ i.kind == TubeItem::List ? 1 : 2, 0, i.id, "", i.title }, true); }
bool Twitch::back() { Level l; { std::lock_guard g(m_); if (levels_.size() < 2) return false; levels_.pop_back(); l = levels_.back(); levels_.pop_back(); } show(l, true); return true; }
void Twitch::again() { fresh_ = true; Level l; { std::lock_guard g(m_); if (levels_.empty()) return; l = levels_.back(); levels_.pop_back(); } show(l, true); }
void Twitch::more(int) { std::string after; Level l; { std::lock_guard g(m_); if (after_.empty() || asking_ || levels_.empty() || view_.rows.empty() || view_.rows[0].items.size() > 400) return; asking_ = true; after = after_; l = levels_.back(); } push(0, [this, l, after, number = number_.load()] { if (number == number_) list(l, number, after); }); }

void Twitch::list(Level l, int number, const std::string &after) {
    int status = 200; TubePage p; const Text *none = &tr::mediaEmpty; const auto get = [&](const std::string &q, const J &variables) { return J::parse(ask(q, text(variables), status), nullptr, false); }; const std::string from = after.empty() ? "" : ", after: " + text(after);
    const auto add = [&](TubeRow &&r) { if (!r.items.empty()) p.rows.push_back(std::move(r)); }; const auto grid = [&](const J &connection, const auto &make) { TubeRow r; each(connection, [&](const J &n) { if (TubeItem v = make(n); !v.id.empty()) r.items.push_back(v); }); p.more = cursor(connection); add(std::move(r)); }; const auto live = [](const J &n) { return liveItem(n, at(n, "broadcaster")); };
    if (l.kind == 1) grid(at(at(get("query CategoryStreams($name: String!) { game(name: $name) { streams(first: 30" + from + tongue() + ") { edges { cursor node { " STREAM " broadcaster { login displayName } } } } } }", { { "name", l.id } }), "game"), "streams"), live);
    else if (l.kind == 2) {
        const J u = at(get("query Channel($login: String!) { user(login: $login) { login displayName profileImageURL(width: 300) stream { " STREAM " } past: videos(first: 30, type: ARCHIVE, sort: TIME) { " VIDEO " } best: videos(first: 20, type: HIGHLIGHT, sort: TIME) { " VIDEO " } "
            "clips(first: 30, criteria: {period: LAST_MONTH}) { edges { node { slug title viewCount durationSeconds thumbnailURL game { name displayName } } } } } }", { { "login", l.id } }), "user");
        if (u.is_object()) {
            const TubeItem who = channelItem(u); TubeRow on, past, best, clips; on.name = &tr::tubeLive; past.name = &tr::twitchPast; best.name = &tr::twitchBest; clips.name = &tr::twitchClips; if (const J &s = at(u, "stream"); s.is_object()) on.items.push_back(liveItem(s, u)); each(at(u, "past"), [&](const J &n) { past.items.push_back(videoItem(n, who)); }); each(at(u, "best"), [&](const J &n) { best.items.push_back(videoItem(n, who)); }); each(at(u, "clips"), [&](const J &n) { clips.items.push_back(clipItem(n, who)); });
            add(std::move(on)); add(std::move(past)); add(std::move(best)); add(std::move(clips));
        }
        none = &tr::twitchOffline;
    } else switch (l.place) {
    case Search: if (!l.words.empty()) {
        const J j = get("query Search($query: String!) { searchUsers(userQuery: $query, first: 30) { edges { node { login displayName profileImageURL(width: 300) stream { " STREAM " } } } } searchCategories(query: $query, first: 20) { edges { node { id name displayName boxArtURL(width: 285, height: 380) viewersCount } } } }", { { "query", l.words } });
        TubeRow on, off, all; on.name = &tr::tubeLive; off.name = &tr::twitchChannels; all.name = &tr::twitchCategories; each(at(j, "searchUsers"), [&](const J &u) { if (const J &s = at(u, "stream"); s.is_object()) on.items.push_back(liveItem(s, u)); else off.items.push_back(channelItem(u)); }); each(at(j, "searchCategories"), [&](const J &n) { all.items.push_back(categoryItem(n)); }); add(std::move(on)); add(std::move(off)); add(std::move(all));
    } break;
    case Followed: {
        std::vector<TubeItem> theirs; account_.followed(theirs, quit_, fresh_.exchange(false)); std::vector<std::string> all; std::set<std::string> once; { std::lock_guard g(m_); for (const TubeItem &f : follows_) if (once.insert(f.id).second) all.push_back(f.id); for (const TubeItem &f : theirs) if (!hidden_.count(f.id) && once.insert(f.id).second) all.push_back(plain(f.id)); } none = &tr::twitchNone;
        TubeRow on, off; on.name = &tr::tubeLive; off.name = &tr::twitchOff; std::vector<std::pair<double, TubeItem>> order;
        for (size_t from = 0; from < all.size() && number == number_; from += 100) {       // (Twitch answers for a hundred at a time)
            std::string names; for (size_t i = from; i < std::min(from + 100, all.size()); ++i) names += (names.empty() ? "\"" : ",\"") + all[i] + "\"";
            const J j = get("query Followed { users(logins: [" + names + "]) { login displayName profileImageURL(width: 300) stream { " STREAM " } } }", J::object()); if (const J &a = at(j, "users"); a.is_array()) for (const J &u : a) { if (!u.is_object()) continue; if (const J &s = at(u, "stream"); s.is_object()) order.push_back({ num(s, "viewersCount"), liveItem(s, u) }); else off.items.push_back(channelItem(u)); }
        }
        std::stable_sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; }); for (auto &x : order) on.items.push_back(std::move(x.second)); add(std::move(on)); add(std::move(off)); break; }
    case Categories: grid(at(get("query TopCategories { games(first: 30" + from + ") { edges { cursor node { id name displayName viewersCount boxArtURL(width: 285, height: 380) } } } }", J::object()), "games"), categoryItem); break;
    default: grid(at(get("query TopStreams { streams(first: 30" + from + tongue() + ") { edges { cursor node { " STREAM " broadcaster { login displayName } } } } }", J::object()), "streams"), live); break;
    }
    std::lock_guard g(m_); if (number != number_) return; ++changes_; view_.busy = asking_ = false;
    for (TubeRow &r : p.rows) for (TubeItem &i : r.items) { if (const auto f = files_.find(i.picture); f != files_.end()) i.pictureFile = f->second; for (const auto &s : seen_) if (s.first == i.id && s.second.second > 0) i.seen = int(100 * s.second.first / s.second.second); }
    if (!after.empty()) {                              // more of the same: what is there already does not come again (the lists move while one looks)
        after_.clear(); if (p.rows.empty() || view_.rows.empty()) return; std::vector<TubeItem> &have = view_.rows[0].items; std::set<std::string> known; for (const TubeItem &i : have) known.insert(i.id); size_t fresh = 0; for (TubeItem &i : p.rows[0].items) if (known.insert(i.id).second) { have.push_back(std::move(i)); ++fresh; }
        if (fresh) after_ = p.more;
        return;
    }
    view_.message = !p.rows.empty() || (l.kind == 0 && l.place == Search && l.words.empty()) ? nullptr : status != 200 ? &tr::twitchAway : none; view_.rows = std::move(p.rows); after_ = p.more; ++view_.number;
}

void Twitch::want(const TubeItem &i) { { std::lock_guard l(m_); if (i.picture.compare(0, 4, "http") != 0 || !asked_.insert(i.picture).second) return; wanted_.push_front(i); if (wanted_.size() > 60) { asked_.erase(wanted_.back().picture); wanted_.pop_back(); } } push(1, [this] { picture(); }); }
void Twitch::picture() {
    std::string url; { std::lock_guard l(m_); if (wanted_.empty()) return; url = wanted_.front().picture; wanted_.pop_front(); } const std::string file = folder_ + "/pictures/" + hash(url) + ".jpg"; struct stat st{}; bool there = stat(file.c_str(), &st) == 0 && st.st_size > 0;
    if (!there) { net::Request r; r.url = url; r.stop = &quit_; r.seconds = 15; const net::Reply a = net::fetch(r); there = a.ok() && a.body.size() > 100 && put(file, a.body); }
    if (!there) return;
    std::lock_guard l(m_); ++changes_; files_[url] = file; for (TubeRow &r : view_.rows) for (TubeItem &x : r.items) if (x.picture == url) x.pictureFile = file;
}

// ---- what plays

void Twitch::stop() { ++film_; std::lock_guard l(m_); if (hush_) *hush_ = true; if (live_) live_->stop(); if (state_ != State::None && now_.list == "video") save(); state_ = State::None; reel_ = {}; live_.reset(); said_.clear(); ++saidChanges_; }
void Twitch::play(const TubeItem &item, double from) {
    stop(); const int film = ++film_; bool talk; { std::lock_guard l(m_); state_ = State::Looking; why_ = nullptr; whyMore_.clear(); refusal_.clear(); now_ = item; told_ = 0; talk = talk_ && item.live; }
    push(2, [this, item, from, film] { look(item, from, film); }); if (!talk) return;
    auto hush = std::make_shared<std::atomic<bool>>(false); { std::lock_guard l(m_); hush_ = hush; } push(3, [this, login = item.id, hush] { listen(login, *hush); });
}
Site::State Twitch::state() { std::lock_guard l(m_); return state_; }
Reel Twitch::reel() { std::lock_guard l(m_); return reel_; }
const Text *Twitch::why(std::string &more) { std::lock_guard l(m_); more = whyMore_; return why_; }
TubeItem Twitch::now() { std::lock_guard l(m_); return now_; }
bool Twitch::goesOn() { std::lock_guard l(m_); return live_ && live_->goesOn(); }
bool Twitch::waits() { std::lock_guard l(m_); return live_ && live_->waits(); }
int Twitch::spared() { std::lock_guard l(m_); return live_ ? live_->spared() : 0; }
void Twitch::progress(double at, double duration, bool ended) {
    std::lock_guard l(m_); if (now_.list != "video" || duration <= 0) return; if (ended || at > duration - 20) at = 0; const auto f = std::find_if(seen_.begin(), seen_.end(), [&](const auto &x) { return x.first == now_.id; }); if (f != seen_.end()) seen_.erase(f);
    seen_.push_front({ now_.id, { at, duration } }); if (ended || clockNow() - told_ > 20) { told_ = clockNow(); save(); }
}

void Twitch::look(TubeItem item, double from, int film) {
    int height; { std::lock_guard l(m_); height = height_; } Reel r; std::shared_ptr<TwitchLive> live; int status = 200; const Text *why = nullptr;
    if (item.live) {
        std::string first; status = visit(item.id, TwitchLive::Embed, quit_, first);
        if (status == 200) { live = std::make_shared<TwitchLive>([this, login = item.id](int kind, const std::atomic<bool> &stop, std::string &list) { return visit(login, kind, stop, list); }, first, std::vector<std::string>{ kAgent }, height); r.picture = live; } else if (status == 404) why = &tr::twitchOffline;
    } else if (item.list == "clip") {
        const J j = J::parse(ask("query Clip($slug: ID!) { clip(slug: $slug) { videoQualities { quality frameRate sourceURL } playbackAccessToken(params: {platform: \"web\", playerBackend: \"mediaplayer\", playerType: \"site\"}) { value signature } } }", text(J{ { "slug", item.id } }), status), nullptr, false);
        const J &c = at(j, "clip"), &t = at(c, "playbackAccessToken"); std::string best; int lines = 0; if (const J &q = at(c, "videoQualities"); q.is_array()) for (const J &x : q) { const int h = std::atoi(str(x, "quality").c_str()); if (best.empty() || (h <= height && (h > lines || lines > height)) || (lines > height && h < lines)) { best = str(x, "sourceURL"); lines = h; } }
        if (best.empty()) { if (status == 200) status = 404; } else r.picture = std::make_shared<WebFile>(best + "?sig=" + str(t, "signature") + "&token=" + net::escape(str(t, "value")), std::vector<std::string>{ kAgent });
    } else {
        std::string all; status = past(item.id, quit_, all, &r.duration); const std::vector<Hls::Choice> c = Hls::choices(all, "https://usher.ttvnw.net/", height);
        if (status == 200 && c.empty()) status = 0;
        if (status == 200) { r.picture = std::make_shared<Past>(c[0].url, std::vector<std::string>{ kAgent }, true); if (from < 0) { from = 0; std::lock_guard l(m_); for (const auto &s : seen_) if (s.first == item.id && s.second.first > 10) from = s.second.first; } }
    }
    r.start = std::max(0., item.live ? 0. : from); std::lock_guard l(m_); if (film != film_) return;
    if (r.picture) { reel_ = r; live_ = live; state_ = State::Ready; return; }
    if (!why && status == 403) why = refusal_.find("geoblock") != std::string::npos ? &tr::twitchRegion : &tr::twitchSubs; else if (!why) why = status == 0 || status >= 500 ? &tr::twitchAway : &tr::tubeCannot;
    why_ = why; state_ = State::Failed;
}

}  // namespace vey
