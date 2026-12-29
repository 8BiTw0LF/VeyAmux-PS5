#include "live.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <utility>

#include "../retro.h"

namespace vey {

namespace {
constexpr double kNone = 1e9, kRound = double(1ll << 33) / 90000;           // where a part's own time begins again
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool starts(const std::string &s, const char *with) { return s.compare(0, std::strlen(with), with) == 0; }
std::string field(const std::string &l, const char *name) {
    const std::string k = std::string(name) + "=\""; const size_t p = l.find(k); if (p == std::string::npos || (p && l[p - 1] != ',' && l[p - 1] != ':')) return {};
    const size_t e = l.find('"', p + k.size()); return e == std::string::npos ? "" : l.substr(p + k.size(), e - p - k.size());
}
double number(const std::string &l, const char *name) { const std::string k = std::string(",") + name + "="; const size_t p = l.find(k); return p == std::string::npos ? -1 : std::atof(l.c_str() + p + k.size()); }
}  // namespace

double TwitchLive::when(const std::string &s) {
    int y, m, d, h, n; double sec; char zone = 'Z'; int zh = 0, zm = 0; const int got = std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%lf%c%d:%d", &y, &m, &d, &h, &n, &sec, &zone, &zh, &zm); if (got < 6 || m < 1 || m > 12) return -1;
    y -= m <= 2; const long long era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return double(days * 86400 + h * 3600 + n * 60) + sec - (zone == '+' ? 1 : zone == '-' ? -1 : 0) * (zh * 3600 + zm * 60);
}

TwitchLive::List TwitchLive::understand(const std::string &text, const std::string &url, double zero) {
    List out; double at = -1, length = 0, elapsed = -1; std::vector<std::pair<double, bool>> sources; long long number0 = 0; std::string title; std::vector<std::pair<double, double>> ads; out.sewn = text.find("stitched") != std::string::npos || text.find("X-TV-TWITCH-AD") != std::string::npos;
    std::vector<std::string> titles; for (size_t from = 0; from < text.size();) {
        const size_t end = std::min(text.find('\n', from), text.size()); std::string l = text.substr(from, end - from); from = end + 1; while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); if (l.empty()) continue;
        if (starts(l, "#EXT-X-TARGETDURATION:")) out.target = std::clamp(std::atof(l.c_str() + 22), 1., 10.);
        else if (starts(l, "#EXT-X-MEDIA-SEQUENCE:")) number0 = std::atoll(l.c_str() + 22);
        else if (starts(l, "#EXT-X-PROGRAM-DATE-TIME:")) { if (const double t = when(l.substr(25)); t > 0) { if (out.parts.empty() && elapsed >= 0) out.zero = t - elapsed; at = t; out.dated = true; } }
        else if (starts(l, "#EXT-X-TWITCH-ELAPSED-SECS:")) elapsed = std::atof(l.c_str() + 27);
        else if (starts(l, "#EXT-X-DATERANGE:")) { if (l.find("STREAM-SOURCE=\"") != std::string::npos) { if (const double t = when(field(l, "START-DATE")); t > 0) sources.push_back({ t, l.find("STREAM-SOURCE=\"live\"") != std::string::npos }); } else if (l.find("stitched") != std::string::npos || l.find("X-TV-TWITCH-AD") != std::string::npos) if (const double t = when(field(l, "START-DATE")), n = ::vey::number(l, "DURATION"); t > 0 && n > 0) ads.push_back({ t, t + n }); }
        else if (starts(l, "#EXTINF:")) { length = std::atof(l.c_str() + 8); const size_t c = l.find(','); title = c == std::string::npos ? "" : l.substr(c + 1); }
        else if (starts(l, "#EXT-X-MAP:")) out.head = Hls::beside(url, field(l, "URI"));
        else if (starts(l, "#EXT-X-KEY:") && l.find("METHOD=NONE") == std::string::npos) out.locked = true;
        else if (starts(l, "#EXT-X-ENDLIST")) out.over = true;
        else if (l[0] != '#') { if (at < 0) at = elapsed >= 0 ? zero + elapsed : double(number0) * out.target; out.parts.push_back({ Hls::beside(url, l), at, length, false }); titles.push_back(title); at += length; length = 0; title.clear(); }
    }
    // Twitch calls the broadcast's own parts "live". Without that word one only counts as such when nothing at all in the list speaks of advertisements
    for (auto &a : ads) for (const auto &s : sources) if (s.second && s.first > a.first) a.second = std::min(a.second, s.first);      // (its time can say more than it was: Twitch says when the broadcast goes on)
    std::sort(sources.begin(), sources.end()); for (size_t i = 0; i < out.parts.size(); ++i) { Part &p = out.parts[i]; const double mid = p.at + p.length / 2; p.ad = titles[i].empty() ? out.sewn : titles[i] != "live"; for (const auto &a : ads) p.ad |= mid > a.first && mid < a.second; for (size_t k = sources.size(); k-- > 0;) if (sources[k].first <= mid) { p.ad |= !sources[k].second; break; } }
    if (!out.parts.empty() && out.parts[0].ad) out.zero = 0;
    return out;
}

namespace {
struct Seen { size_t at; double time; bool whole; };           // a picture that begins in this packet
template <class F> void pictures(const std::string &b, F f) {
    const auto u = [&](size_t i) { return uint32_t(uint8_t(b[i])); };
    for (size_t p = 0; p + 188 <= b.size() && b[p] == 0x47; p += 188) {
        if (!(u(p + 1) & 0x40) || !(u(p + 3) & 0x10)) continue;
        size_t a = p + 4; bool whole = false; if (u(p + 3) & 0x20) { whole = u(a) && (u(a + 1) & 0x40); a += 1 + u(a); }
        if (a + 14 > p + 188 || u(a) || u(a + 1) || u(a + 2) != 1 || (u(a + 3) & 0xf0) != 0xe0 || !(u(a + 7) & 0x80)) continue;
        const int64_t t = int64_t(u(a + 9) >> 1 & 7) << 30 | int64_t(u(a + 10)) << 22 | int64_t(u(a + 11) >> 1) << 15 | int64_t(u(a + 12)) << 7 | int64_t(u(a + 13) >> 1);
        if (!f(Seen{ p, double(t) / 90000, whole })) return;
    }
}
}  // namespace
double TwitchLive::stamp(const std::string &b) { double first = -1; pictures(b, [&](const Seen &x) { first = x.time; return false; }); return first; }
bool TwitchLive::cut(std::string &b, double from) {
    size_t at = std::string::npos; pictures(b, [&](const Seen &x) { if (!x.whole || std::remainder(x.time - from, kRound) < -.1) return true; at = x.at; return false; }); if (at == std::string::npos) return false;
    std::string head; int map = -1; for (size_t p = 0; p + 188 <= b.size() && b[p] == 0x47 && (p < at || p < 188 * 8); p += 188) {      // what says how it is put together stays in front
        const auto u = [&](size_t i) { return uint32_t(uint8_t(b[p + i])); }; const int id = int((u(1) & 0x1f) << 8 | u(2)); if (id != 0 && id != map) continue;
        if (id == 0 && map < 0 && (u(1) & 0x40)) { const size_t t = 4 + ((u(3) & 0x20) ? 1 + u(4) : 0), e = t + 1 + u(t) + 8; if (e + 4 <= 188) map = int((u(e + 2) & 0x1f) << 8 | u(e + 3)); }
        head.append(b, p, 188); if (id == map) break;
    }
    b = head + b.substr(at); return true;
}

net::Reply TwitchLive::get(const std::string &url) { net::Request r; r.url = url; r.headers = headers_; r.seconds = 10; r.stop = &stop_; r.line = &line_; return net::fetch(r); }
bool TwitchLive::rest(double seconds) { for (const double to = clockNow() + seconds; !stop_ && clockNow() < to;) std::this_thread::sleep_for(std::chrono::milliseconds(40)); return !stop_; }

// Finds out where a kind of player gets its list: as many lines and pictures a second as what plays now, when it has that
int TwitchLive::ways(int kind) {
    std::string all; int status = 200; if (!first_.empty() && kind == Embed) all = std::exchange(first_, ""); else status = ask_(kind, stop_, all); way_[kind] = {}; said_ = status; if (status != 200) return status;
    const std::vector<Hls::Choice> c = Hls::choices(all, "https://usher.ttvnw.net/", height_); if (c.empty()) return 0;
    const Hls::Choice *best = &c[0]; if (wanted_.height) { for (const Hls::Choice &x : c) if (x.height == wanted_.height && (best->height != wanted_.height || (x.rate == wanted_.rate && best->rate != wanted_.rate))) best = &x; } else wanted_ = { "", c[0].height, c[0].rate };
    way_[kind] = { best->url, best->height, best->rate }; return 200;
}
bool TwitchLive::look(int kind, List &out) {                   // its list as it is now; a visit that is over is begun again once
    for (int i = 0; i < 2 && !stop_; ++i) {
        const bool fresh = way_[kind].url.empty(); if (fresh && ways(kind) != 200) { if (kind == Recording) none_ = clockNow() + 45; return false; }
        const net::Reply a = get(way_[kind].url); if (a.ok()) {
            out = understand(a.body, way_[kind].url, kind == Recording ? zero_ : 0); if (kind != Recording && out.zero > 0) zero_ = out.zero;
            if (kind == Recording && !out.dated && zero_ <= 0 && last_ > 0) { none_ = clockNow() + 45; return false; }      // (nobody can say where in it we are)
            return !out.locked && !out.parts.empty();
        }
        way_[kind].url.clear(); if (fresh) break;
    }
    return false;
}
void TwitchLive::take(int kind, List &&l) { now_ = kind; list_ = std::move(l); seen_ = idle_ = clockNow(); home_at_ = seen_ + (kind == Recording ? 4 : 15); far_ = 0; }
bool TwitchLive::around(bool ads) {                            // another list, with none of them at its end
    static const char *const names[] = { "embed", "its own recording", "a phone", "popout", "autoplay" };
    if (clockNow() < hunt_) return false;
    for (const int kind : { Recording, Embed, Phone, Popout, Small }) {
        if (kind == now_ || stop_ || (kind == Recording && clockNow() < none_)) continue;
        List l; if (look(kind, l) && l.clean()) { logLine("twitch: %s; it goes on as %s, %d lines", ads ? "advertisements" : "it stopped", names[kind], way_[kind].height); if (kind != Recording && kind != Small) home_ = kind; take(kind, std::move(l)); spared_ += ads; return true; }
        if (kind != home_) way_[kind].url.clear();             // (the next visit may be spared them; the first is kept, as only there do its advertisements come to an end)
    }
    hunt_ = clockNow() + 2.5; return false;
}
// From the recording back to the broadcast, and from a small picture to the one that was chosen: as soon as there are no advertisements left there
void TwitchLive::home() {
    home_at_ = clockNow() + (now_ == Recording ? 4 : 15);
    for (const int kind : { home_, int(Embed), int(Recording) }) {
        List l; if (kind == now_ || (kind == Embed && kind != home_ && now_ == Recording) || (kind == Recording && clockNow() < none_)) continue;
        if (!look(kind, l) || !l.clean() || way_[kind].height < way_[now_].height) { if (kind != home_) way_[kind].url.clear(); continue; }
        const Part *from = nullptr; for (const Part &p : l.parts) if (!p.ad && p.at >= last_ - p.length * .3) { from = &p; break; }
        if (now_ == Recording && from && from->at - played_ > .7 && ++far_ < 4) return;       // (it is not that far yet: a little later nothing is lost)
        logLine("twitch: back to the broadcast, %d lines", way_[kind].height); if (kind != Recording) home_ = kind; take(kind, std::move(l)); return;
    }
}
const TwitchLive::Part *TwitchLive::next() const { for (const Part &p : list_.parts) if (!p.ad && (p.at >= last_ - p.length * .3 || (now_ == Recording && p.at + p.length > last_ + .5))) return &p; return nullptr; }

bool TwitchLive::fill(bool first) {                            // the next part, or nothing in body_: the end, for now (anew_) or for good
    body_.clear(); at_ = 0; idle_ = clockNow();
    while (!stop_) {
        if ((now_ == Recording || way_[now_].height < wanted_.height) && clockNow() > home_at_) home();
        const Part *p = next(); const double pace = now_ == Recording ? 2.5 : 1;
        if (!p || !list_.clean()) {
            if (seen_ && clockNow() - seen_ < pace && !rest(pace - (clockNow() - seen_))) return false;
            List l; seen_ = clockNow(); if (look(now_, l)) { list_ = std::move(l); gone_ = 0; } else if (stop_) return false; else if (++gone_ > 2) { if (said_ == 404 && now_ != Recording) return true; if (now_ == Recording) { now_ = home_; gone_ = 0; continue; } if (around(false)) { gone_ = 0; continue; } if (gone_ > 25) return false; }
            if (!list_.clean() && !stop_) { if (around(true)) continue; if (stop_) return false; }
            p = next(); if (!p) {
                if (list_.over && now_ != Recording && (list_.clean() || ++ended_ > 8)) return true;
                if (clockNow() - idle_ > 25 && list_.clean()) { idle_ = clockNow(); way_[now_].url.clear(); if (now_ == Recording) now_ = home_; }      // (a list that stands still: a new visit)
                waits_ = !list_.clean() && !list_.parts.empty(); continue;
            }
        }
        waits_ = false;
        if (first && p->at - last_ > 10) {                     // the beginning (or after a long pause): some seconds from the end, so that there is time to wait for the recording, which grows ten seconds at a time
            const size_t back = now_ == Recording ? 2 : 7; std::vector<const Part *> ready; for (const Part &x : list_.parts) if (!x.ad) ready.push_back(&x); p = ready[ready.size() > back ? ready.size() - back : 0]; last_ = p->at; behind_ = ready.back()->at + ready.back()->length - p->at;
        }
        // What does not follow on what was given last (another size, a gap) is opened as a new film: nothing in the player has to put up with it
        const Way &w = way_[now_]; const bool same = w.height == playing_.height && (w.rate == playing_.rate || !w.rate || !playing_.rate) && list_.head == head_;
        if (!first && (!same || p->at - played_ > .7)) { anew_ = true; return true; }
        const Part part = *p; const bool within = part.at < last_ - part.length * .3; net::Reply a = get(part.url); if (stop_) return false;
        const double end = part.at + part.length; if (!a.ok() || a.body.empty()) { logLine("twitch: a part is missing (%d)", a.status); last_ = end; continue; }
        double from = part.at; if (within) { if (off_ != kNone && list_.head.empty() && cut(a.body, off_ + std::fmod(last_, kRound))) from = last_; else if (!first) { anew_ = true; return true; } }      // (the recording's parts are longer: this one is entered in the middle)
        if (const double s = stamp(a.body); s >= 0) {
            const double off = s - std::fmod(from, kRound); if (!first && off_ != kNone && std::fabs(std::remainder(off - off_, kRound)) > 1) { anew_ = true; return true; }
            off_ = off;
        }
        if (first) { playing_ = w; head_ = list_.head; if (!head_.empty()) { const net::Reply h = get(head_); if (!h.ok()) { head_.clear(); last_ = end; continue; } body_ = h.body; } }
        body_ += a.body; played_ = last_ = end; return true;
    }
    return false;
}

bool TwitchLive::begin(double, std::string &error) {
    done_ = 0; anew_ = false; if (last_ == 0) off_ = kNone; if (!fill(true)) { error = "stopped"; return false; }
    if (body_.empty()) { error = "the broadcast is over"; return false; }
    return true;
}
int TwitchLive::read(uint8_t *to, int count) {
    if (at_ >= body_.size()) { if (anew_) return 0; if (!fill(false)) return -1; if (body_.empty()) return 0; }
    const size_t n = std::min(size_t(count), body_.size() - at_); std::memcpy(to, body_.data() + at_, n); at_ += n; done_ += int64_t(n); return int(n);
}
bool TwitchLive::goesOn() { if (!anew_) return false; stop_ = false; return true; }

}  // namespace vey
