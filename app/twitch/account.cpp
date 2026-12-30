#include "account.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../external/tinygltf/json.hpp"
#include "../media/net.h"
#include "../retro.h"

namespace vey {
namespace {

using J = nlohmann::json;
constexpr const char *kOwn = "lyhplzjwmqhe3bzuippirw2wdvhlco", *kFollows = "user:read:follows";
std::string outside(const char *name, const char *own) {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv(name)) return t;
#else
    (void)name;
#endif
    return own;
}
std::string door() { return outside("VEYAMUX_TWITCH_ID", "https://id.twitch.tv"); }
std::string desk() { return outside("VEYAMUX_TWITCH_API", "https://api.twitch.tv"); }
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string str(const J &j, const char *key) { if (!j.is_object()) return ""; const auto i = j.find(key); return i != j.end() && i->is_string() ? i->get<std::string>() : ""; }
double num(const J &j, const char *key, double other) { if (!j.is_object()) return other; const auto i = j.find(key); return i != j.end() && i->is_number() ? i->get<double>() : other; }
J parse(const std::string &s) { return J::parse(s, nullptr, false); }
net::Reply send(const char *path, const std::string &form, const std::atomic<bool> &stop) { net::Request r; r.url = door() + path; r.post = true; r.body = form; r.headers = { "Content-Type: application/x-www-form-urlencoded" }; r.seconds = 15; r.stop = &stop; return net::fetch(r); }
bool named(const std::string &id) { return id.size() >= 10 && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }); }

}  // namespace

void TwitchAccount::open(const std::string &folder) {
    std::lock_guard l(m_); file_ = folder + "/account.json"; id_ = kOwn; if (std::ifstream f(folder + "/client.txt"); f) { std::string own; f >> own; if (named(own)) id_ = own; }
    std::ifstream f(file_); const J j = J::parse(f, nullptr, false); refresh_ = str(j, "id") == id_ ? str(j, "refresh") : ""; access_.clear(); until_ = listed_ = 0; follows_.clear();       // (a key belongs to the number it was given to)
}
void TwitchAccount::save() {                           // (m_ held)
    if (refresh_.empty()) { unlink(file_.c_str()); return; }
    const std::string part = file_ + ".new", text = J{ { "id", id_ }, { "refresh", refresh_ } }.dump(); unlink(part.c_str()); const int f = ::open(part.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    const bool ok = f >= 0 && ::write(f, text.data(), text.size()) == ssize_t(text.size()); if (f >= 0) ::close(f);
    if (!ok || std::rename(part.c_str(), file_.c_str()) != 0) logLine("twitch: the account could not be kept");
}
bool TwitchAccount::ready() { std::lock_guard l(m_); return !id_.empty(); }
bool TwitchAccount::in() { std::lock_guard l(m_); return !refresh_.empty(); }

bool TwitchAccount::begin(Code &out, const std::atomic<bool> &stop) {
    std::string id; { std::lock_guard l(m_); id = id_; } if (id.empty()) return false;
    const net::Reply a = send("/oauth2/device", "client_id=" + id + "&scopes=" + net::escape(kFollows), stop); const J j = parse(a.body);
    out.shown = str(j, "user_code"); out.secret = str(j, "device_code"); out.link = str(j, "verification_uri"); out.every = std::clamp(num(j, "interval", 5), 1., 60.); out.lasts = std::clamp(num(j, "expires_in", 1800), 60., 3600.); out.address = "twitch.tv/activate";
    if (out.link.compare(0, 30, "https://www.twitch.tv/activate") != 0) out.link = "https://www.twitch.tv/activate";        // (nobody is sent anywhere else)
    if (a.ok() && !out.shown.empty() && !out.secret.empty()) return true;
    logLine("twitch: no code to sign in with: %d %s", a.status, str(j, "message").substr(0, 60).c_str()); return false;
}
bool TwitchAccount::take(const std::string &answer) {
    const J j = parse(answer); const std::string access = str(j, "access_token"), refresh = str(j, "refresh_token"); if (access.empty()) return false;
    std::lock_guard l(m_); access_ = access; if (!refresh.empty()) refresh_ = refresh; until_ = clockNow() + std::max(60., num(j, "expires_in", 3600) - 300); save(); return !refresh_.empty();
}
TwitchAccount::Answer TwitchAccount::ask(const Code &c, const std::atomic<bool> &stop) {
    std::string id; { std::lock_guard l(m_); id = id_; } const net::Reply a = send("/oauth2/token", "client_id=" + id + "&scopes=" + net::escape(kFollows) + "&device_code=" + net::escape(c.secret) + "&grant_type=" + net::escape("urn:ietf:params:oauth:grant-type:device_code"), stop);
    if (a.ok()) { std::lock_guard k(one_); { std::lock_guard l(m_); user_.clear(); follows_.clear(); listed_ = 0; } if (take(a.body)) { logLine("twitch: signed in"); return Answer::In; } return Answer::Over; }
    if (a.status == 0 || a.status >= 500) return Answer::Wait;
    const std::string m = str(parse(a.body), "message"); if (m == "authorization_pending") return Answer::Wait;
    if (m == "slow_down" || a.status == 429) return Answer::Slower;
    logLine("twitch: not signed in: %d %s", a.status, m.substr(0, 60).c_str()); return Answer::Over;
}
void TwitchAccount::out(const std::atomic<bool> &stop) {
    std::lock_guard k(one_); std::string id, key; { std::lock_guard l(m_); id = id_; key = access_; access_.clear(); refresh_.clear(); user_.clear(); follows_.clear(); until_ = listed_ = 0; save(); }
    if (!key.empty()) send("/oauth2/revoke", "client_id=" + id + "&token=" + net::escape(key), stop);
}
std::string TwitchAccount::access(const std::atomic<bool> &stop, bool anew) {
    std::lock_guard k(one_); std::string id, refresh; { std::lock_guard l(m_); if (refresh_.empty()) return ""; if (!anew && !access_.empty() && clockNow() < until_) return access_; id = id_; refresh = refresh_; }
    const net::Reply a = send("/oauth2/token", "grant_type=refresh_token&client_id=" + id + "&refresh_token=" + net::escape(refresh), stop);
    if (a.ok() && take(a.body)) { std::lock_guard l(m_); return access_; }
    if (a.status == 400 || a.status == 401) { logLine("twitch: it wants the person to sign in again"); std::lock_guard l(m_); refresh_.clear(); access_.clear(); save(); } else logLine("twitch: the key could not be renewed: %d", a.status);
    return "";
}
bool TwitchAccount::follows(const std::string &login) { std::lock_guard l(m_); return std::any_of(follows_.begin(), follows_.end(), [&](const TubeItem &f) { return f.id == login; }); }
bool TwitchAccount::followed(std::vector<TubeItem> &all, const std::atomic<bool> &stop, bool fresh) {
    std::string id, user; { std::lock_guard l(m_); if (refresh_.empty()) return false; if (!fresh && listed_ > 0 && clockNow() - listed_ < 600) { all = follows_; return true; } id = id_; user = user_; }
    std::string key = access(stop, false); bool renewed = false; int status = 0;
    const auto get = [&](const std::string &path) {
        for (;;) {
            if (key.empty()) { status = 401; return J(); }
            net::Request r; r.url = desk() + path; r.headers = { "Authorization: Bearer " + key, "Client-Id: " + id }; r.seconds = 15; r.stop = &stop; const net::Reply a = net::fetch(r); status = a.status;
            if (a.status == 401 && !renewed) { renewed = true; key = access(stop, true); continue; }
            return a.ok() ? parse(a.body) : J();
        } };
    const auto data = [](const J &j) { if (!j.is_object()) return J(J::array()); const auto d = j.find("data"); return d != j.end() && d->is_array() ? *d : J(J::array()); };
    if (user.empty()) { const J u = data(get("/helix/users")); if (!u.empty()) user = str(u[0], "id"); if (user.empty()) { logLine("twitch: it does not say who is signed in: %d", status); return false; } }
    std::vector<TubeItem> out; std::string after;
    for (int page = 0; page < 10; ++page) {
        const J j = get("/helix/channels/followed?user_id=" + net::escape(user) + "&first=100" + (after.empty() ? "" : "&after=" + net::escape(after))); if (!j.is_object()) { logLine("twitch: who is followed could not be had: %d", status); return false; }
        for (const J &c : data(j)) { TubeItem v; v.kind = TubeItem::Channel; v.id = v.channelId = str(c, "broadcaster_login"); v.title = v.channel = str(c, "broadcaster_name"); if (v.title.empty()) v.title = v.channel = v.id; if (!v.id.empty()) out.push_back(v); }
        const auto p = j.find("pagination"); after = p == j.end() ? "" : str(*p, "cursor"); if (after.empty()) break;
    }
    std::lock_guard l(m_); if (refresh_.empty()) return false; user_ = user; follows_ = out; listed_ = clockNow(); all = std::move(out); return true;
}

}  // namespace vey
