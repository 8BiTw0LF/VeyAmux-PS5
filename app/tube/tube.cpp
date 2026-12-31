#include "tube.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <random>

#include <dirent.h>
#include <fcntl.h>
#include <mbedtls/sha256.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../external/tinygltf/json.hpp"
#include "../media/hls.h"
#include "../retro.h"
#include "sabr.h"

namespace vey {

using J = nlohmann::json;
namespace {
enum { Tv, Vision, OldTv, Web, Phone };
constexpr const char *kTongues[8] = { "en", "da", "de", "es", "fr", "sv", "nb", "ru" };
std::string root() {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_TUBE")) return t;
#endif
    return "https://www.youtube.com";
}
std::string helpers() {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_TUBE")) return t;
#endif
    return "https://sponsor.ajay.app";
}
std::string text(const std::string &s) { return J(s).dump(-1, ' ', false, J::error_handler_t::replace); }
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string str(const J &j, const char *key) { if (!j.is_object()) return {}; const auto i = j.find(key); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
double num(const J &j, const char *key) { if (!j.is_object()) return 0; const auto i = j.find(key); return i != j.end() && i->is_number() ? i->get<double>() : 0; }
std::string hash(const std::string &s) { uint64_t h = 14695981039346656037ull; for (const char c : s) h = (h ^ uint8_t(c)) * 1099511628211ull; char t[17]; std::snprintf(t, sizeof(t), "%016llx", static_cast<unsigned long long>(h)); return t; }
std::string half(const std::string &id) { uint8_t h[32]; char t[5]; mbedtls_sha256(reinterpret_cast<const uint8_t *>(id.data()), id.size(), h, 0); std::snprintf(t, sizeof(t), "%02x%02x", h[0], h[1]); return t; }       // (only the beginning of the video's hash is told: many videos share it)
uint32_t chance() {                                    // for names only: a visit's, and this television's
    static std::mutex m; static std::mt19937_64 r; static bool first = true; std::lock_guard l(m); if (std::exchange(first, false)) { uint64_t seed = 0; std::ifstream f("/dev/urandom", std::ios::binary); f.read(reinterpret_cast<char *>(&seed), sizeof(seed)); r.seed(seed ^ uint64_t(std::chrono::system_clock::now().time_since_epoch().count()) * 0x9E3779B97F4A7C15ull); }
    return uint32_t(r() >> 32);
}
std::string nonce() { static const char all[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; std::string s; for (int i = 0; i < 16; ++i) s += all[chance() & 63]; return s; }
std::string after(const std::string &t, const char *key, size_t from = 0) {      // "key": "value"
    size_t p = t.find(key, from); if (p == std::string::npos) return {};
    p = t.find_first_not_of(" \t\r\n", p + std::strlen(key)); if (p == std::string::npos || t[p] != ':') return {};
    p = t.find_first_not_of(" \t\r\n", p + 1); if (p == std::string::npos || t[p] != '"') return {};
    const size_t e = t.find('"', p + 1); if (e == std::string::npos || e - p > 1400) return {};
    std::string v = t.substr(p + 1, e - p - 1); for (size_t i; (i = v.find("\\/")) != std::string::npos;) v.erase(i, 1); for (size_t i; (i = v.find("\\u003d")) != std::string::npos;) v.replace(i, 6, "="); for (size_t i; (i = v.find("\\x3d")) != std::string::npos;) v.replace(i, 4, "="); return v;
}
std::string piece(const std::string &url, const std::string &key) { const std::string k = key + "="; for (size_t at = url.find('?'); at != std::string::npos; at = url.find('&', at + 1)) if (url.compare(at + 1, k.size(), k) == 0) { const size_t f = at + 1 + k.size(); return url.substr(f, url.find('&', f) - f); } return {}; }
bool put(const std::string &file, const std::string &text, mode_t mode) {
    const std::string part = file + ".new"; unlink(part.c_str()); const int fd = ::open(part.c_str(), O_CREAT | O_EXCL | O_WRONLY, mode); if (fd < 0) return false;
    ::close(fd); { std::ofstream f(part, std::ios::binary); f << text; if (!f.flush()) return false; } return std::rename(part.c_str(), file.c_str()) == 0;
}
J write(const TubeItem &v) { return { { "id", v.id }, { "title", v.title }, { "channel", v.channel }, { "channelId", v.channelId }, { "detail", v.detail }, { "badge", v.badge }, { "picture", v.picture } }; }
TubeItem item(const J &j) { TubeItem v; v.id = str(j, "id"); v.title = str(j, "title"); v.channel = str(j, "channel"); v.channelId = str(j, "channelId"); v.detail = str(j, "detail"); v.badge = str(j, "badge"); v.picture = str(j, "picture"); return v; }
}  // namespace

// The apps YouTube knows, as SmartTube has them (MediaServiceCore ea0e04a)
const YouTube::Voice YouTube::kVoices[5] = {
    {"TV", "TVHTML5", "7.20260901.15.00", "7", "Mozilla/5.0 (Linux armeabi-v7a; Android 7.1.2; Fire OS 6.0) Cobalt/22.lts.3.306369-gold (unlike Gecko) v8/8.8.278.8-jit gles Starboard/13, Amazon_ATV_mediatek8695_2019/NS6294 (Amazon, AFTMM, Wireless) com.amazon.firetv.youtube/22.3.r2.v66.0", "", "", "Cobalt", "22.lts.3.306369-gold"},
    {"VISIONOS", "VISIONOS", "1.02", "101", "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15", "RealityDevice17,1", "26.5.23O471", "Safari", "605.1.15"},
    {"TV_DOWNGRADED", "TVHTML5", "5.20260901", "7", "Mozilla/5.0 (DirectFB; Linux x86_64) Cobalt/4.13031-qa (unlike Gecko) Starboard/1", "", "", "Cobalt", "4.13031-qa"},
    {"WEB_SAFARI", "WEB", "2.20260907.06.00", "1", "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/15.5 Safari/605.1.15,gzip(gfe)", "", "", "Safari", "605.1.15"},
    {"IOS", "iOS", "21.26.4", "5", "com.google.ios.youtube/21.26.4 (iPhone16,2; U; CPU iOS 18_3_2 like Mac OS X;)", "iPhone16,2", "18.3.2.22D82", "", ""},
};

// ---- threads

YouTube::~YouTube() { stop(); quit_ = true; ++sign_; { std::lock_guard l(m_); } cv_.notify_all(); for (std::thread &t : threads_) if (t.joinable()) t.join(); }
void YouTube::push(int which, std::function<void()> job) {
    { std::lock_guard l(m_); jobs_[which].push_back(std::move(job)); if (!threads_[which].joinable()) threads_[which] = std::thread([this, which] { work(which); }); } cv_.notify_all();
}
void YouTube::work(int which) {
    for (;;) { std::function<void()> job; { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || !jobs_[which].empty(); }); if (jobs_[which].empty() || (quit_ && which != 3)) return; job = std::move(jobs_[which].front()); jobs_[which].pop_front(); } job(); }
}

// ---- what is kept

void YouTube::load() {
    { std::ifstream f(folder_ + "/account.json"); const J j = J::parse(f, nullptr, false); clientId_ = str(j, "id"); clientSecret_ = str(j, "secret"); refresh_ = str(j, "refresh"); device_ = str(j, "device"); agent_ = str(j, "agent"); }
    std::ifstream f(folder_ + "/seen.json"); const J j = J::parse(f, nullptr, false); seen_.clear(); queue_.clear();
    if (j.is_object()) { if (const auto a = j.find("seen"); a != j.end() && a->is_array()) for (const J &x : *a) if (TubeItem v = item(x); !v.id.empty()) seen_.push_back({ v, num(x, "at"), num(x, "length") }); if (const auto a = j.find("queue"); a != j.end() && a->is_array()) for (const J &x : *a) if (TubeItem v = item(x); !v.id.empty()) queue_.push_back(v); }
    // pictures that nobody has looked at for long make room
    const std::string dir = folder_ + "/pictures"; std::vector<std::pair<time_t, std::string>> all; if (DIR *d = opendir(dir.c_str())) { while (const dirent *e = readdir(d)) { struct stat st{}; const std::string p = dir + "/" + e->d_name; if (e->d_name[0] != '.' && stat(p.c_str(), &st) == 0) all.push_back({ st.st_mtime, p }); } closedir(d); }
    if (all.size() > 1200) { std::sort(all.begin(), all.end()); for (size_t i = 0; i < all.size() - 800; ++i) unlink(all[i].second.c_str()); }
}
void YouTube::save() { if (!put(folder_ + "/account.json", J{ { "id", clientId_ }, { "secret", clientSecret_ }, { "refresh", refresh_ }, { "device", device_ }, { "agent", agent_ } }.dump(), 0600)) logLine("tube: the account could not be kept"); }
void YouTube::keepSeen() {                                // (m_ held)
    J s = J::array(), q = J::array(); while (seen_.size() > 300) seen_.pop_back();
    for (const Seen &x : seen_) { J j = write(x.item); j["at"] = x.at; j["length"] = x.length; s.push_back(j); }
    for (const TubeItem &x : queue_) q.push_back(write(x));
    put(folder_ + "/seen.json", J{ { "seen", s }, { "queue", q } }.dump(-1, ' ', false, J::error_handler_t::replace), 0600);
}

// ---- asking

std::string YouTube::ask(int which, const std::string &endpoint, const std::string &fields, int &status, bool mine, int seconds, const std::string &visitor, net::Line *line) {
    const Voice &v = kVoices[which]; std::string version = v.version; { std::lock_guard l(m_); if (which == Tv && !known_[mine].version.empty()) version = known_[mine].version; }
    std::string body = "{\"context\":{\"client\":{\"clientName\":" + text(v.name) + ",\"clientVersion\":" + text(version) + ",\"clientScreen\":\"WATCH\",\"userAgent\":" + text(v.agent) + ",\"hl\":\"" + kTongues[language_] + "\"";
    const auto add = [&](const char *key, const char *value) { if (value[0]) body += std::string(",\"") + key + "\":" + text(value); }; add("browserName", v.browser); add("browserVersion", v.browserVersion); add("deviceModel", v.model); add("osVersion", v.system);
    if (endpoint != "player" && (which == Tv || which == OldTv)) body += ",\"tvAppInfo\":{\"appQuality\":\"TV_APP_QUALITY_FULL_ANIMATION\",\"zylonLeftNav\":true},\"webpSupport\":false,\"animatedWebpSupport\":true";
    if (!visitor.empty()) body += ",\"visitorData\":" + text(visitor);
    body += "}}" + (fields.empty() ? "" : "," + fields) + "}";
    net::Request r; r.url = root() + "/youtubei/v1/" + endpoint; r.post = true; r.body = body; r.seconds = seconds; r.stop = &quit_; r.line = line;
    r.headers = { "Content-Type: application/json", "Accept: application/json", std::string("User-Agent: ") + v.agent, std::string("X-YouTube-Client-Name: ") + v.number, "X-YouTube-Client-Version: " + version }; if (!visitor.empty()) r.headers.push_back("X-Goog-Visitor-Id: " + visitor);
    if (mine) { const std::string key = token(); if (key.empty()) { status = 401; return {}; } r.headers.push_back("Authorization: Bearer " + key); }
    const net::Reply a = net::fetch(r); status = a.status; if (!a.ok()) logLine("tube: %s as %s: %d", endpoint.c_str(), v.tag, a.status); return a.ok() ? a.body : "";
}
// what the TV app would know when it asks for a video: its version, its player's age, and who is visiting
void YouTube::about(net::Line &line, bool mine) {
    { std::lock_guard l(m_); if (known_[mine].until > clockNow()) return; }
    const auto get = [&](const std::string &path) { net::Request r; r.url = root() + path; r.headers = { "Accept: */*", std::string("User-Agent: ") + kVoices[Tv].agent, "Cookie: SOCS=CAI" }; r.seconds = 12; r.stop = &quit_; r.line = &line; return net::fetch(r); };      // (the cookie: no to all that is not needed)
    Known k; { std::lock_guard l(m_); k = known_[mine]; } const net::Reply page = get("/tv"); k.until = clockNow() + (page.ok() ? 3600 : 30);
    if (page.ok()) {
        for (const char *key : { "\"INNERTUBE_CLIENT_VERSION\"", "\"INNERTUBE_CONTEXT_CLIENT_VERSION\"" }) if (const std::string v = after(page.body, key); v.compare(0, 2, "7.") == 0 && v.size() < 34 && v.find_first_not_of("0123456789.") == std::string::npos) { k.version = v; break; }
        for (const char *key : { "\"visitorData\"", "\"VISITOR_DATA\"" }) if (const std::string v = after(page.body, key); !v.empty() && v.find_first_of(" \r\n\\") == std::string::npos) { k.visitor = v; break; }
        std::string script; for (const char *key : { "\"player_url\"", "\"PLAYER_JS_URL\"", "\"jsUrl\"" }) if (script = after(page.body, key); !script.empty()) break;
        if (script.compare(0, 23, "https://www.youtube.com") == 0) script.erase(0, 23);
        if (script.compare(0, 10, "/s/player/") == 0 && script.find("..") == std::string::npos && (script != k.script || !k.stamp)) {
            const net::Reply s = get(script); if (size_t p = s.body.find("signatureTimestamp"); s.ok() && p != std::string::npos) { p = s.body.find_first_of("0123456789", p); if (p != std::string::npos) { k.stamp = std::atoi(s.body.substr(p, 9).c_str()); k.script = script; } }
        }
    }
    logLine("tube: the TV page: %d, version %s, player %d%s", page.status, k.version.empty() ? "unknown" : k.version.c_str(), k.stamp, k.visitor.empty() ? ", no visitor" : ""); std::lock_guard l(m_); known_[mine] = k;
}

// ---- signing in, as a television does it

std::string YouTube::token() {
    std::lock_guard k(keyM_); std::string refresh, id, secret; { std::lock_guard l(m_); if (refresh_.empty()) return {}; if (!access_.empty() && clockNow() < accessUntil_) return access_; refresh = refresh_; id = clientId_; secret = clientSecret_; }
    net::Request r; r.url = root() + "/o/oauth2/token"; r.post = true; r.seconds = 15; r.headers = { "Content-Type: application/json", "User-Agent: " + agent() }; r.body = J{ { "refresh_token", refresh }, { "client_id", id }, { "client_secret", secret }, { "grant_type", "refresh_token" } }.dump();
    const net::Reply a = net::fetch(r); const J j = J::parse(a.body, nullptr, false); const std::string key = str(j, "access_token"); std::lock_guard l(m_);
    if (key.empty()) { const std::string e = str(j, "error"); logLine("tube: no access key: %d %s", a.status, e == "invalid_grant" ? "invalid_grant" : ""); if (e == "invalid_grant") { refresh_.clear(); save(); } return {}; }
    access_ = key; accessUntil_ = clockNow() + std::max(60., num(j, "expires_in") - 120); return access_;
}
bool YouTube::television() {
    { std::lock_guard l(m_); if (!clientId_.empty() && !clientSecret_.empty()) return true; }
    // YouTube shows each kind of television another page, and not all of them say it
    static const char *const agents[] = { kVoices[Tv].agent, kVoices[OldTv].agent, "Mozilla/5.0(SMART-TV; Linux; Tizen 4.0.0.2) AppleWebkit/605.1.15 (KHTML, like Gecko) SamsungBrowser/9.2 TV Safari/605.1.15" };
    int fetched = 0; std::string id, secret, how; net::Line line; line.cookies = true;
    for (const char *agent : agents) {
        const auto get = [&](const std::string &path) { net::Request r; r.url = root() + path; r.headers = { "Accept: */*", std::string("User-Agent: ") + agent, "Cookie: SOCS=CAI" }; r.seconds = 40; r.stop = &quit_; r.line = &line; return net::fetch(r); };
        const auto done = [&] { std::lock_guard l(m_); clientId_ = id; clientSecret_ = secret; agent_ = agent; if (device_.empty()) { char t[40]; std::snprintf(t, sizeof(t), "%08x-%04x-4%03x-8%03x-%08x%04x", chance(), chance() & 0xffff, chance() & 0xfff, chance() & 0xfff, chance(), chance() & 0xffff); device_ = t; } save(); logLine("tube: the way to sign in was found (%d scripts)", fetched); return true; };
        const net::Reply page = get("/tv"); std::vector<std::string> queue; if (page.ok()) { if (tube::television(page.body, id, secret)) return done(); queue = tube::scripts(page.body); }
        how += " " + std::to_string(page.status) + "/" + std::to_string(page.body.size() / 1024) + "k/" + std::to_string(queue.size()) + (page.body.find("consent.youtube.com") != std::string::npos ? " consent" : "") + (page.body.find("unusual traffic") != std::string::npos ? " refused" : "");
        for (size_t i = 0; i < queue.size() && fetched < 14 && !quit_; ++i) {
            const net::Reply a = get(queue[i]); ++fetched; if (!a.ok()) { how += " (" + std::to_string(a.status) + ")"; continue; }
            if (tube::television(a.body, id, secret)) return done();
            const auto more = [&](const std::string &u) { if (queue.size() < 8 && std::find(queue.begin(), queue.end(), u) == queue.end()) queue.push_back(u); };
            std::string other = queue[i]; if (const size_t p = other.find("/dg=0/"); p != std::string::npos) other.replace(p, 6, "/exm=base/ed=1/");         // (the loader has the rest of the app beside it)
            if (const size_t p = other.find("/m=base"); p != std::string::npos) other.replace(p, 7, "/m=main");
            more(other); for (const std::string &u : tube::scripts(a.body)) more(u);
        }
    }
    logLine("tube: YouTube's pages for televisions did not say how to sign in:%s", how.c_str()); return false;
}
std::string YouTube::agent() { std::lock_guard l(m_); return agent_.empty() ? kVoices[Tv].agent : agent_; }
void YouTube::signIn() { const int number = ++sign_; { std::lock_guard l(m_); ++changes_; view_.busy = true; view_.message = nullptr; view_.code.clear(); } push(3, [this, number] { code(number); }); }
void YouTube::signOut() { { std::lock_guard k(keyM_); std::lock_guard l(m_); refresh_.clear(); access_.clear(); known_[1] = {}; save(); } go(Home); }
void YouTube::code(int number) {
    const auto over = [&](const Text *t) { std::lock_guard l(m_); ++changes_; if (number == sign_) { view_.busy = false; view_.code.clear(); view_.message = t; } };
    if (!television()) { over(&tr::tubeAway); return; }
    std::string id, secret, device; { std::lock_guard l(m_); id = clientId_; secret = clientSecret_; device = device_; }
    const auto post = [&](const char *path, const J &body) { net::Request r; r.url = root() + path; r.post = true; r.body = body.dump(); r.headers = { "Content-Type: application/json", "User-Agent: " + agent() }; r.stop = &quit_; return net::fetch(r); };
    const net::Reply a = post("/o/oauth2/device/code", { { "client_id", id }, { "device_id", device }, { "model_name", "ytlr::" }, { "scope", "http://gdata.youtube.com https://www.googleapis.com/auth/youtube-paid-content" } }); const J j = J::parse(a.body, nullptr, false);
    const std::string secretCode = str(j, "device_code"), shown = str(j, "user_code"); std::string where = str(j, "verification_url"); if (secretCode.empty() || shown.empty()) { logLine("tube: no code to sign in with: %d %s", a.status, str(j, "error").substr(0, 40).c_str()); { std::lock_guard l(m_); clientId_.clear(); } over(&tr::tubeAway); return; }
    if (where.empty()) where = "https://www.youtube.com/activate";
    if (const size_t p = where.find("://"); p != std::string::npos) where.erase(0, p + 3);
    { std::lock_guard l(m_); if (number != sign_) return; ++changes_; view_.busy = false; view_.code = shown; view_.address = where; }
    double every = std::clamp(num(j, "interval"), 1., 60.); const double until = clockNow() + std::clamp(num(j, "expires_in"), 60., 3600.);
    while (clockNow() < until) {
        for (double w = 0; w < every; w += .1) { if (number != sign_ || quit_) return; std::this_thread::sleep_for(std::chrono::milliseconds(100)); }
        const net::Reply t = post("/o/oauth2/token", { { "code", secretCode }, { "client_id", id }, { "client_secret", secret }, { "grant_type", "http://oauth.net/grant_type/device/1.0" } }); if (number != sign_ || quit_) return;
        const J k = J::parse(t.body, nullptr, false); const std::string error = str(k, "error"), refresh = str(k, "refresh_token"); if (t.status == 0 || error == "authorization_pending") continue;
        if (error == "slow_down") { every += 5; continue; }
        if (refresh.empty()) { logLine("tube: not signed in: %d %s", t.status, error.substr(0, 40).c_str()); break; }
        { std::lock_guard l(m_); refresh_ = refresh; access_ = str(k, "access_token"); accessUntil_ = clockNow() + std::max(60., num(k, "expires_in") - 120); known_[1] = {}; view_.code.clear(); save(); } logLine("tube: signed in"); go(Home); return;
    }
    over(&tr::mediaFailed);
}

// ---- where it is

void YouTube::open(const std::string &folder) {
    bool fresh; { std::lock_guard l(m_); fresh = folder_ != folder; if (fresh) { folder_ = folder; for (const std::string &d : { folder.substr(0, folder.rfind('/')), folder, folder + "/pictures" }) mkdir(d.c_str(), 0777); load(); } }
    if (fresh || levels_.empty()) go(Home);
}
void YouTube::wants(const Wish &w, int language) { std::lock_guard l(m_); wish_ = w; language_ = language; }
YouTube::Wish YouTube::wishes() { std::lock_guard l(m_); return wish_; }
bool YouTube::view(View &out, int &seen) { std::lock_guard l(m_); if (seen == changes_) return false; seen = changes_; out = view_; out.signedIn = !refresh_.empty(); if (!levels_.empty()) out.title = levels_.back().title; return true; }
void YouTube::show(Level l, bool deeper) { const int number = ++number_; { std::lock_guard g(m_); ++changes_; if (!deeper) levels_.clear(); levels_.push_back(l); view_.rows.clear(); view_.message = nullptr; view_.busy = true; view_.code.clear(); ++view_.number; pageMore_.clear(); wanted_.clear(); } push(0, [this, l, number] { if (number == number_) list(l, number); }); }
void YouTube::go(int p, const std::string &words) { ++sign_; show({ Place(p), "", "", words, words }, false); }
void YouTube::enter(const TubeItem &i) { if (i.kind != TubeItem::Video) show({ Places, i.id, i.params, "", i.title }, true); }
bool YouTube::back() { Level l; { std::lock_guard g(m_); if (levels_.size() < 2) return false; levels_.pop_back(); l = levels_.back(); levels_.pop_back(); } show(l, true); return true; }
void YouTube::again() { Level l; { std::lock_guard g(m_); if (levels_.empty()) return; l = levels_.back(); levels_.pop_back(); } show(l, true); }

void YouTube::clean(TubePage &p) {                        // what is not wanted goes, and what is known of the rest is filled in
    std::lock_guard l(m_);
    for (TubeRow &r : p.rows) {
        for (TubeItem &i : r.items) { if (const auto f = files_.find(i.picture); f != files_.end()) i.pictureFile = f->second; if (wish_.titles) if (const auto t = titles_.find(i.id); t != titles_.end() && !t->second.empty()) i.title = t->second; for (const Seen &s : seen_) if (s.item.id == i.id && s.length > 0) i.seen = std::max(i.seen, int(100 * s.at / s.length)); }
        r.items.erase(std::remove_if(r.items.begin(), r.items.end(), [&](const TubeItem &i) { return (i.tall && !wish_.shorts) || (wish_.unseen && i.kind == TubeItem::Video && i.seen >= 80); }), r.items.end());
    }
    p.rows.erase(std::remove_if(p.rows.begin(), p.rows.end(), [](const TubeRow &r) { return r.items.empty(); }), p.rows.end());
}
void YouTube::done(TubePage p, int number, const Text *message) { clean(p); std::lock_guard l(m_); if (number != number_) return; ++changes_; view_.busy = false; view_.message = p.rows.empty() ? message ? message : &tr::mediaEmpty : nullptr; view_.rows = std::move(p.rows); pageMore_ = p.more; ++view_.number; }
void YouTube::list(Level l, int number) {
    bool mine; { std::lock_guard g(m_); mine = !refresh_.empty(); } int status = 200; TubePage p; const auto browse = [&](const std::string &id, const std::string &params = "") { return tube::read(ask(Tv, "browse", "\"browseId\":" + text(id) + (params.empty() ? "" : ",\"params\":" + text(params)), status, mine)); };
    const auto fail = [&] { return status == 401 ? &tr::tubeSignIn : status != 200 ? &tr::tubeAway : nullptr; };
    if (l.place == Queue || (l.place == History && !mine)) { { std::lock_guard g(m_); TubeRow r; if (l.place == Queue) r.items.assign(queue_.begin(), queue_.end()); else for (const Seen &s : seen_) { TubeItem v = s.item; v.seen = s.length > 0 ? int(100 * s.at / s.length) : 0; r.items.push_back(v); } p.rows.push_back(r); } if (wishes().unseen) for (TubeRow &r : p.rows) for (TubeItem &i : r.items) i.seen = 0; done(p, number, l.place == Queue ? &tr::tubeNoQueue : nullptr); return; }
    if (!mine && (l.place == Subscriptions || l.place == Lists || l.place == Liked)) { done({}, number, &tr::tubeSignIn); return; }
    switch (l.place) {
    case Search: if (l.words.empty()) { done({}, number, nullptr); return; } p = tube::read(ask(Tv, "search", "\"query\":" + text(l.words), status, false)); break;
    case Home: p = browse("default"); if (p.rows.empty()) { const int first = status; for (const char *t : { "FEtopics_music", "FEtopics_gaming", "FEtopics_news" }) { TubePage q = browse(t); for (size_t i = 0; i < std::min<size_t>(q.rows.size(), 3); ++i) p.rows.push_back(q.rows[i]); } if (p.rows.empty() && status == 200) status = first; } break;       // (nobody is signed in: there is nothing to go by)
    case Subscriptions: p = browse("FEsubscriptions"); break; case History: p = browse("FEhistory"); break; case Lists: p = browse("FEplaylist_aggregation"); break; case Liked: p = browse("VLLL"); break;
    case Gaming: p = browse("FEtopics_gaming"); break; case Music: p = browse("FEtopics_music"); break; case News: p = browse("FEtopics_news"); break;
    case LiveNow: p = browse("FEtopics_live"); if (p.rows.empty()) p = tube::read(ask(Tv, "search", "\"query\":\"live\",\"params\":\"EgJAAQ%3D%3D\"", status, false)); break;
    default:
        if (l.id.compare(0, 2, "UC") == 0 && l.params.empty()) { TubePage newest = browse("VLUU" + l.id.substr(2)); if (number != number_) return; p = browse(l.id); if (!newest.rows.empty()) { newest.rows[0].title.clear(); newest.rows[0].name = &tr::tubeNewest; newest.rows[0].more = newest.more; p.rows.insert(p.rows.begin(), newest.rows[0]); } }
        else p = browse(l.id, l.params);
    }
    done(std::move(p), number, fail());
}
void YouTube::more(int row) {
    std::string way; int number = number_; bool mine; Place place;
    { std::lock_guard l(m_); if (view_.busy || levels_.empty()) return; std::string &from = row < 0 ? pageMore_ : size_t(row) < view_.rows.size() ? view_.rows[size_t(row)].more : pageMore_; if (from.empty()) return; way = std::exchange(from, ""); mine = !refresh_.empty(); place = levels_.back().place; }
    push(0, [this, way, row, number, mine, place] {
        if (number != number_) return;
        int status = 0; TubePage p = tube::read(ask(Tv, place == Search ? "search" : "browse", "\"continuation\":" + text(way), status, mine && place != Search)); clean(p); std::lock_guard l(m_); if (number != number_) return;
        ++changes_;
        const auto join = [](std::vector<TubeItem> &to, std::vector<TubeItem> &from) { for (TubeItem &i : from) if (std::none_of(to.begin(), to.end(), [&](const TubeItem &o) { return o.id == i.id; })) to.push_back(std::move(i)); };
        if (row >= 0 && size_t(row) < view_.rows.size()) { TubeRow &r = view_.rows[size_t(row)]; for (TubeRow &x : p.rows) join(r.items, x.items); r.more = p.more; }
        else { for (TubeRow &x : p.rows) if (x.title.empty() && !view_.rows.empty() && view_.rows.back().title.empty() && !view_.rows.back().name) join(view_.rows.back().items, x.items); else view_.rows.push_back(std::move(x)); pageMore_ = p.more; }
    });
}

// ---- pictures and better titles: fetched when they are on the screen, the last wanted first

void YouTube::want(const TubeItem &i) {
    { std::lock_guard l(m_); if (i.id.empty() || !asked_.insert(i.id + i.picture).second) return; wanted_.push_front(i); if (wanted_.size() > 60) { asked_.erase(wanted_.back().id + wanted_.back().picture); wanted_.pop_back(); } }
    push(1, [this] { picture(); });
}
void YouTube::picture() {
    TubeItem i; bool titles; { std::lock_guard l(m_); if (wanted_.empty()) return; i = wanted_.front(); wanted_.pop_front(); titles = wish_.titles && i.kind == TubeItem::Video && !titles_.count(i.id); }
    std::string url = i.picture; if (i.kind == TubeItem::Video && (url.empty() || url.find("webp") != std::string::npos)) url = "https://i.ytimg.com/vi/" + i.id + "/mqdefault.jpg";
    const std::string file = folder_ + "/pictures/" + hash(url) + ".jpg"; struct stat st{}; bool there = !url.empty() && stat(file.c_str(), &st) == 0 && st.st_size > 0;
    if (!there && !url.empty()) { net::Request r; r.url = url; r.stop = &quit_; r.seconds = 15; const net::Reply a = net::fetch(r); there = a.ok() && a.body.size() > 100 && put(file, a.body, 0644); }
    std::string title; if (titles) { net::Request r; r.url = helpers() + "/api/branding/" + half(i.id); r.stop = &quit_; r.seconds = 6; const net::Reply a = net::fetch(r); if (a.ok()) title = tube::titleFrom(a.body, i.id); }
    std::lock_guard l(m_); ++changes_; if (there) files_[i.picture] = file;
    if (titles) titles_[i.id] = title;
    for (TubeRow &r : view_.rows) for (TubeItem &x : r.items) { if (there && x.picture == i.picture && x.id == i.id) x.pictureFile = file; if (!title.empty() && x.id == i.id) x.title = title; }
}

// ---- the queue

void YouTube::line(const TubeItem &i) { std::lock_guard l(m_); const auto at = std::find_if(queue_.begin(), queue_.end(), [&](const TubeItem &x) { return x.id == i.id; }); if (at != queue_.end()) queue_.erase(at); else if (i.kind == TubeItem::Video) queue_.push_back(i); keepSeen(); }
bool YouTube::inLine(const TubeItem &item) { std::lock_guard l(m_); return std::any_of(queue_.begin(), queue_.end(), [&](const TubeItem &x) { return x.id == item.id; }); }

// ---- a video

void YouTube::play(const TubeItem &item, double from) {
    stop(); const int film = ++film_; { std::lock_guard l(m_); state_ = State::Looking; reel_ = {}; why_ = nullptr; whyMore_.clear(); now_ = item; hasNext_ = false; skips_.clear(); words_.clear(); liked_ = 0; subscribed_ = false; watched_.clear(); nonce_ = nonce(); told_ = at_ = from_ = length_ = 0; queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](const TubeItem &x) { return x.id == item.id; }), queue_.end()); }
    push(2, [this, item, from, film] { look(item, from, film); }); push(1, [this, item, film] { extras(item, film); });
}
YouTube::State YouTube::state() { std::lock_guard l(m_); return state_; }
Reel YouTube::reel() { std::lock_guard l(m_); return reel_; }
const Text *YouTube::why(std::string &more) { std::lock_guard l(m_); more = whyMore_; return why_; }
TubeItem YouTube::now() { std::lock_guard l(m_); return now_; }
std::vector<TubeSkip> YouTube::skips() { std::lock_guard l(m_); return skips_; }
std::vector<std::pair<std::string, std::string>> YouTube::takeSubtitles() { std::lock_guard l(m_); return std::exchange(words_, {}); }
bool YouTube::next(TubeItem &out) { std::lock_guard l(m_); if (!queue_.empty()) { out = queue_.front(); return true; } out = next_; return hasNext_; }
int YouTube::liked() { std::lock_guard l(m_); return liked_; }
bool YouTube::subscribed() { std::lock_guard l(m_); return subscribed_; }

void YouTube::look(TubeItem item, double from, int film) {
    bool signedIn; int last, height; { std::lock_guard l(m_); signedIn = !refresh_.empty(); last = lastVoice_; height = wish_.height; } net::Line lines[2]; lines[1].cookies = true; std::string reason; const Text *why = &tr::tubeCannot;
    static const int guest[5] = { Tv, Vision, OldTv, Web, Phone }, member[5] = { Tv, Vision, OldTv, Web, Phone };
    // Yes to a question is not yes to its video: a voice counts only when the first of it comes
    const auto start = [&](const tube::Answer &a) { if (a.live) return 0.; std::lock_guard l(m_); if (from >= 0) return from; double t = 0; for (const Seen &s : seen_) if (s.item.id == item.id && s.length > 0 && s.at > 10 && s.at < s.length * .95) t = s.at; return t == 0 && item.seen > 2 && item.seen < 95 ? a.length * item.seen / 100 : t; };
    net::Line file; const auto comes = [&](const std::string &url, const std::vector<std::string> &as, int64_t from, int64_t count) { net::Request r; r.url = url; r.headers = as; r.headers.push_back("Range: bytes=" + std::to_string(from) + "-" + std::to_string(from + count - 1)); r.stop = &quit_; r.line = &file; r.seconds = 10; const int s = net::fetch(r).status; if (s != 206 && s != 200) logLine("tube: its file, %lld bytes at %lld: %d", static_cast<long long>(count), static_cast<long long>(from), s); return s == 206 || s == 200; };
    const auto all = [&](const tube::Format &f, const std::vector<std::string> &as) { return comes(f.url, as, 0, std::min<int64_t>(f.size, 512 << 10)) && (f.size < 4 << 20 || comes(f.url, as, f.size / 2, 64 << 10)); };      // (a few bytes come even when the rest does not)
    std::vector<int> failed; const auto shut = [&](int voice) { logLine("tube: %s's videos do not come; another way is tried", kVoices[voice].tag); why = &tr::tubeRefused; failed.push_back(voice); };
    Reel spare, maybe; tube::Answer spareOf, maybeOf; int spareVoice = 0, spareLines = 0, maybeVoice = 0, maybeLines = 0; std::string spareWhat, maybeWhat; bool parts; { std::lock_guard l(m_); parts = shutParts_ <= clockNow(); }      // in parts, as a broadcast: when nothing else comes
    const auto ready = [&](Reel r, const tube::Answer &a, int voice, const std::string &what, bool inParts = false) {
        const double begin = start(a); std::lock_guard l(m_); if (film != film_) return true;
        for (const int f : failed) shut_[f] = clockNow() + 600;       // (only now is it known that it was not the video)
        r.start = begin; r.duration = a.live ? 0 : a.length; reel_ = r; inParts_ = inParts; state_ = State::Ready; lastVoice_ = voice; from_ = at_ = begin; length_ = a.length; if (now_.title.empty()) now_.title = a.title; if (now_.channel.empty()) now_.channel = a.channel; now_.channelId = a.channelId; now_.live = a.live; logLine("tube: %s, as %s", what.c_str(), kVoices[voice].tag); return true;
    };
    for (int k = 0; k < 5 && !quit_ && film == film_; ++k) {
        const int voice = signedIn ? member[k] : guest[(k + int(std::find(guest, guest + 5, last) - guest)) % 5]; const bool mine = signedIn && (voice == Tv || voice == OldTv); about(lines[mine], mine); Known known; std::string cpn; { std::lock_guard l(m_); known = known_[mine]; cpn = nonce_; }
        std::string stamp; if ((known.stamp >= 10000 && known.stamp <= 99999) || (voice == Tv && known.stamp >= 10000000)) stamp = ",\"signatureTimestamp\":" + std::to_string(known.stamp);
        const std::string fields = "\"playbackContext\":{\"contentPlaybackContext\":{\"html5Preference\":\"HTML5_PREF_WANTS\",\"lactMilliseconds\":60000" + stamp + "},\"devicePlaybackCapabilities\":{\"supportsVp9Encoding\":true,\"supportXhr\":" + (voice == Tv || voice == OldTv ? "false" : "true") + "}},\"videoId\":" + text(item.id) + ",\"cpn\":" + text(cpn);
        int status = 0; const tube::Answer a = tube::understand(ask(voice, "player", fields, status, mine, 12, known.visitor, &lines[mine])); if (film != film_) return;
        if (status == 0) { why = &tr::tubeAway; continue; }
        if (!a.visitor.empty()) { std::lock_guard l(m_); if (known_[mine].visitor.empty()) known_[mine].visitor = a.visitor; }
        if (mine && a.status == "OK" && !a.watched.empty()) { std::lock_guard l(m_); if (watched_.empty()) watched_ = a.watched; }
        if (a.status != "OK") {
            logLine("tube: as %s: %s", kVoices[voice].tag, a.status.c_str()); if (!a.reason.empty()) reason = a.reason;
            if (a.soon) { why = &tr::tubeSoon; break; }
            if (a.status == "LOGIN_REQUIRED" || a.status == "AGE_CHECK_REQUIRED" || a.status == "AGE_VERIFICATION_REQUIRED" || a.status == "CONTENT_CHECK_REQUIRED") { if (signedIn && !mine) continue; why = signedIn ? &tr::tubeCannot : &tr::tubeSignInVideo; break; }        // (YouTube wants to know who is watching: that is for the viewer to answer)
            continue;
        }
        if (a.id != item.id) continue;
        const bool deep = wishes().hdr;                 // (an HDR screen: the HDR one, where there is one as fine)
        const std::vector<std::string> as = { std::string("User-Agent: ") + kVoices[voice].agent };
        tube::Format best, with; const int most = tube::pick(a, height, true, best, with, deep) ? std::min(best.width, best.height) : 0;       // (as fine as it is there at all)
        if (!a.live && !a.hls.empty() && parts && (!spare.picture || spareLines < most)) {
            net::Request r; r.url = a.hls; r.headers = as; r.stop = &quit_; r.seconds = 10; const net::Reply m = net::fetch(r); const auto c = Hls::choices(m.body, a.hls, std::min(height, 2160));
            if (!c.empty()) logLine("tube: in parts, as %s: up to %d lines of %d", kVoices[voice].tag, c[0].height, most);
            if (!c.empty() && (!spare.picture || c[0].height > spareLines)) { spare = {}; spareLines = c[0].height; spare.picture = std::make_shared<Hls>(c[0].url, as, true); if (!c[0].sound.empty()) spare.sound = std::make_shared<Hls>(c[0].sound, as, true); spareOf = a; spareVoice = voice; spareWhat = "in parts, " + std::to_string(c[0].height) + " lines"; }
        }
        if (!a.live) { std::lock_guard l(m_); if ((k < 4 || spare.picture) && shut_[voice] > clockNow()) { why = &tr::tubeRefused; if (spare.picture && spareLines >= most) break; continue; } }
        if (a.live) {
            if (a.hls.empty()) continue;
            net::Request r; r.url = a.hls; r.headers = as; r.stop = &quit_; const net::Reply m = net::fetch(r); const auto all = Hls::choices(m.body, a.hls, std::min(height, 2160)); if (all.empty()) continue;
            Reel reel; reel.picture = std::make_shared<Hls>(all[0].url, as); if (!all[0].sound.empty()) reel.sound = std::make_shared<Hls>(all[0].sound, as); ready(reel, a, voice, "live, " + std::to_string(all[0].height) + " lines"); return;
        }
        tube::Format p, s; const bool files = tube::pick(a, height, false, p, s, deep), here = files && all(p, as) && all(s, as);
        if (here) { Reel reel; reel.picture = std::make_shared<WebFile>(p.url, as, 4 << 20); reel.sound = std::make_shared<WebFile>(s.url, as, 4 << 20, size_t(12) << 20); ready(reel, a, voice, p.kind + (p.hdr ? " HDR " : " ") + std::to_string(p.width) + "x" + std::to_string(p.height) + " at " + std::to_string(p.fps) + ", " + s.kind); }
        else if (const std::string config = sabr::bytes(a.config); !config.empty() && sabr::google(a.sabr) && tube::pick(a, height, true, p, s, deep)) {
            sabr::Track t; t.url = a.sabr; t.agent = kVoices[voice].agent; t.config = config; t.video = a.id; t.version = kVoices[voice].version; if (voice == Tv && !known.version.empty()) t.version = known.version; t.picture = sabr::format(unsigned(p.tag), p.modified, p.tags); t.sound = sabr::format(unsigned(s.tag), s.modified, s.tags); t.client = unsigned(std::atoi(kVoices[voice].number)); t.pictureTag = unsigned(p.tag); t.soundTag = unsigned(s.tag); t.bitrate = unsigned(std::max(1, p.bits)); t.soundBitrate = unsigned(std::max(1, s.bits)); t.height = unsigned(p.height);
            auto picture = std::make_shared<sabr::Pieces>(t, false); if (std::string no; !picture->begin(start(a), no)) { if (quit_ || film != film_) return; shut(voice); continue; }
            Reel reel; reel.picture = picture; reel.sound = std::make_shared<sabr::Pieces>(t, true);
            if (picture->unsure()) { if (std::min(p.width, p.height) > maybeLines) { maybe = reel; maybeOf = a; maybeVoice = voice; maybeLines = std::min(p.width, p.height); maybeWhat = p.kind + (p.hdr ? " HDR " : " ") + std::to_string(p.width) + "x" + std::to_string(p.height) + " at " + std::to_string(p.fps) + " in pieces, for as long as it comes"; } if (spare.picture && spareLines >= most) break; continue; }
            ready(reel, a, voice, p.kind + (p.hdr ? " HDR " : " ") + std::to_string(p.width) + "x" + std::to_string(p.height) + " at " + std::to_string(p.fps) + " in pieces, " + s.kind);
        } else if (files) { if (quit_ || film != film_) return; shut(voice); continue; }
        else { logLine("tube: as %s: nothing to play in %zu formats", kVoices[voice].tag, a.formats.size()); continue; }
        // what is said in it: in the viewer's language, in English, and as it is; and made into the viewer's language when nobody wrote that
        std::vector<tube::Answer::Words> want; const std::string own = kTongues[language_]; const auto is = [](const tube::Answer::Words &w, const std::string &l) { return w.language.compare(0, 2, l == "nb" ? "no" : l) == 0 || w.language.compare(0, 2, l) == 0; };
        for (const bool made : { false, true }) for (const std::string &l : { own, std::string("en") }) for (const auto &w : a.words) if (w.made == made && is(w, l) && std::none_of(want.begin(), want.end(), [&](const auto &o) { return o.language == w.language; })) want.push_back(w);
        for (const auto &w : a.words) if (want.size() < 5 && !w.made && std::none_of(want.begin(), want.end(), [&](const auto &o) { return o.url == w.url; })) want.push_back(w);
        if (want.empty() && !a.words.empty()) want.push_back(a.words[0]);
        if (!want.empty() && !is(want[0], own)) { tube::Answer::Words w = want[0]; w.url += "&tlang=" + std::string(own == "nb" ? "no" : own); w.name += " → " + own; want.insert(want.begin(), w); }
        for (const auto &w : want) { net::Request r; r.url = w.url + "&fmt=vtt"; r.headers = as; r.stop = &quit_; r.seconds = 10; const net::Reply t = net::fetch(r); std::lock_guard l(m_); if (film != film_) return; if (t.ok() && t.body.compare(0, 6, "WEBVTT") == 0) words_.push_back({ w.name, t.body }); }
        return;
    }
    if (maybe.picture && !quit_ && maybeLines > spareLines) { ready(maybe, maybeOf, maybeVoice, maybeWhat); return; }
    if (spare.picture && !quit_) { ready(spare, spareOf, spareVoice, spareWhat, true); return; }
    std::lock_guard l(m_); if (film == film_) { state_ = State::Failed; why_ = why; whyMore_ = reason; }
}
void YouTube::refused() { std::lock_guard l(m_); if (state_ != State::Ready || now_.live) return; if (inParts_) shutParts_ = clockNow() + 600; else shut_[lastVoice_] = clockNow() + 600; logLine("tube: %s's video stopped coming", kVoices[lastVoice_].tag); }
void YouTube::extras(TubeItem item, int film) {
    const Wish w = wishes(); if (film != film_) return;
    if (w.skip) {
        net::Request r; r.url = helpers() + "/api/skipSegments/" + half(item.id) + "?categories=" + net::escape("[\"sponsor\",\"selfpromo\",\"interaction\",\"intro\",\"outro\",\"preview\",\"music_offtopic\",\"poi_highlight\"]"); r.stop = &quit_; r.seconds = 8;
        const net::Reply a = net::fetch(r); std::vector<TubeSkip> s = a.ok() ? tube::skips(a.body, item.id) : std::vector<TubeSkip>(); if (w.all) for (TubeSkip &x : s) if (x.kind != "poi_highlight") x.byItself = true;
        logLine("tube: SponsorBlock: %d, %zu parts", a.status, s.size()); std::lock_guard l(m_); if (film == film_) skips_ = s;
    }
    bool mine; { std::lock_guard l(m_); mine = !refresh_.empty(); } int status = 0; const std::string body = ask(Tv, "next", "\"videoId\":" + text(item.id) + (item.list.empty() ? "" : ",\"playlistId\":" + text(item.list)), status, mine); TubePage p = tube::read(body); clean(p);
    std::lock_guard l(m_); if (film != film_) return;
    bool after = false; const TubeItem *best = nullptr; for (const TubeRow &r : p.rows) for (const TubeItem &i : r.items) { if (i.kind != TubeItem::Video || i.live || i.soon) continue; if (i.id == item.id) { after = true; best = nullptr; continue; } if (!best || (after && !item.list.empty())) { best = &i; after = false; } }
    if (best) { next_ = *best; hasNext_ = true; }
    if (mine) { if (body.find("\"likeStatus\":\"LIKE\"") != std::string::npos) liked_ = 1; else if (body.find("\"likeStatus\":\"DISLIKE\"") != std::string::npos) liked_ = -1; subscribed_ = body.find("\"subscribed\":true") != std::string::npos; }
}
void YouTube::progress(double where, double duration, bool ended) {
    std::lock_guard l(m_); if (state_ != State::Ready) return;
    if (duration > 0) length_ = duration;
    at_ = ended && length_ > 0 ? length_ : where; if (at_ - told_ > -5 && at_ - told_ < 20 && !ended && told_ > 0) return;
    told_ = std::max(.001, at_); if (!now_.live) { TubeItem v = now_; seen_.erase(std::remove_if(seen_.begin(), seen_.end(), [&](const Seen &s) { return s.item.id == v.id; }), seen_.end()); seen_.push_front({ v, at_, length_ }); jobs_[3].push_back([this] { std::lock_guard g(m_); keepSeen(); }); }
    // the account's own history, as the TV app tells it
    if (!watched_.empty() && !refresh_.empty()) jobs_[3].push_back([this, url = watched_, id = now_.id, cpn = nonce_, a = from_, b = at_, n = length_] {
        const std::string ei = piece(url, "ei"), vm = piece(url, "vm"), of = piece(url, "of"), key = token(); if (ei.empty() || vm.empty() || of.empty() || key.empty()) return;
        const auto t = [](double x) { char s[24]; std::snprintf(s, sizeof(s), "%.3f", x); return std::string(s); };
        for (const bool begin : { true, false }) { if (begin && b - a > 30) continue; net::Request r; r.url = root() + "/api/stats/" + (begin ? "playback" : "watchtime") + "?ns=yt&ver=2&docid=" + id + "&cpn=" + cpn + "&ei=" + ei + "&vm=" + vm + "&of=" + of + "&len=" + t(n) + "&cmt=" + t(begin ? a : b) + (begin ? "" : "&st=" + t(a) + "&et=" + t(b)); r.seconds = 10; r.headers = { std::string("User-Agent: ") + kVoices[Tv].agent, "Authorization: Bearer " + key, "Referer: https://www.youtube.com/tv" }; net::fetch(r); }
    });
    if (!threads_[3].joinable()) threads_[3] = std::thread([this] { work(3); });
    cv_.notify_all();
}
void YouTube::stop() { { std::lock_guard l(m_); if (state_ == State::None) return; } const double a = at_; { std::lock_guard l(m_); told_ = 0; } if (a > 5) progress(a, 0); ++film_; std::lock_guard l(m_); state_ = State::None; reel_ = {}; }
void YouTube::like(int which) { std::string id; { std::lock_guard l(m_); if (refresh_.empty()) return; liked_ = which; id = now_.id; } push(3, [this, id, which] { int s; ask(Tv, which > 0 ? "like/like" : which < 0 ? "like/dislike" : "like/removelike", "\"target\":{\"videoId\":" + text(id) + "}", s, true); }); }
void YouTube::subscribe(bool on) { std::string id; { std::lock_guard l(m_); if (refresh_.empty() || now_.channelId.empty()) return; subscribed_ = on; id = now_.channelId; } push(3, [this, id, on] { int s; ask(Tv, on ? "subscription/subscribe" : "subscription/unsubscribe", "\"channelIds\":[" + text(id) + "],\"params\":\"\"", s, true); }); }

}  // namespace vey
