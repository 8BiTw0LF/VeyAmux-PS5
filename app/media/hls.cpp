#include "hls.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "../retro.h"

namespace vey {

namespace {
std::vector<std::string> lines(const std::string &t) { std::vector<std::string> out; for (size_t at = 0; at < t.size();) { const size_t end = std::min(t.find('\n', at), t.size()); std::string l = t.substr(at, end - at); while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); if (!l.empty()) out.push_back(l); at = end + 1; } return out; }
bool starts(const std::string &s, const char *with) { return s.compare(0, std::strlen(with), with) == 0; }
std::string field(const std::string &l, const std::string &name) {      // NAME=value or NAME="value"
    for (size_t at = l.find(name + "="); at != std::string::npos; at = l.find(name + "=", at + 1)) { if (at && l[at - 1] != ',' && l[at - 1] != ':') continue; const size_t from = at + name.size() + 1; if (from < l.size() && l[from] == '"') return l.substr(from + 1, l.find('"', from + 1) - from - 1); return l.substr(from, l.find(',', from) - from); }
    return {};
}
}  // namespace

std::string Hls::beside(const std::string &base, const std::string &name) {
    if (name.find("://") != std::string::npos) return name;
    if (starts(name, "//")) return base.substr(0, base.find(':') + 1) + name;
    const size_t host = base.find("://"), path = base.find('/', host == std::string::npos ? 0 : host + 3); if (!name.empty() && name[0] == '/') return base.substr(0, path) + name;
    const std::string plain = base.substr(0, base.find_first_of("?#")); return plain.substr(0, plain.rfind('/') + 1) + name;
}
std::vector<Hls::Choice> Hls::choices(const std::string &list, const std::string &url, int height) {
    std::vector<Choice> out; const std::vector<std::string> all = lines(list);
    for (size_t i = 0; i < all.size(); ++i) {
        if (!starts(all[i], "#EXT-X-STREAM-INF:")) continue;
        size_t k = i + 1; while (k < all.size() && all[k][0] == '#') ++k; if (k >= all.size()) break;
        Choice c; c.url = beside(url, all[k]); c.bits = std::atoi(field(all[i], "BANDWIDTH").c_str()); c.rate = int(std::atof(field(all[i], "FRAME-RATE").c_str()) + .5); const std::string size = field(all[i], "RESOLUTION"), codecs = field(all[i], "CODECS"); if (const size_t x = size.find('x'); x != std::string::npos) c.height = std::min(std::atoi(size.c_str()), std::atoi(size.c_str() + x + 1));
        if (!size.empty() || codecs.find("avc1") != std::string::npos) {
            if (const std::string group = field(all[i], "AUDIO"); !group.empty()) for (const std::string &l : all) if (starts(l, "#EXT-X-MEDIA:") && field(l, "GROUP-ID") == group && !field(l, "URI").empty()) { if (c.sound.empty() || field(l, "DEFAULT") == "YES") c.sound = beside(url, field(l, "URI")); }
            out.push_back(c);
        }
    }
    std::stable_sort(out.begin(), out.end(), [&](const Choice &a, const Choice &b) { const bool fa = a.height <= height, fb = b.height <= height; if (fa != fb) return fa; if (a.height != b.height) return fa ? a.height > b.height : a.height < b.height; if (a.rate != b.rate) return a.rate > b.rate; if (a.sound.empty() != b.sound.empty()) return a.sound.empty(); return a.bits > b.bits; });
    if (out.empty() && list.find("#EXTINF") != std::string::npos) out.push_back({ url, "", 0, 0, 0 });
    return out;
}

net::Reply Hls::get(const std::string &url) { net::Request r; r.url = url; r.headers = headers_; r.seconds = 15; r.stop = &stop_; r.line = &line_; net::Reply a; for (int i = 0; i < 4 && !stop_; ++i) { a = net::fetch(r); if (a.status == 401 || a.status == 403) refused_ = true; if (a.status != 0 && a.status < 500) break; std::this_thread::sleep_for(std::chrono::milliseconds(250 * (i + 1))); } return a; }
bool Hls::list(std::string &error) {
    net::Reply a = get(url_); if (!a.ok()) { error = a.status ? "the server answered " + std::to_string(a.status) : a.error; return false; }
    weed(a.body);
    parts_.clear(); int64_t number = 0; double length = 0, at = 0; bool cut = false; whole_ = a.body.find("#EXT-X-ENDLIST") != std::string::npos;
    for (const std::string &l : lines(a.body)) {
        if (starts(l, "#EXT-X-TARGETDURATION:")) target_ = std::clamp(std::atof(l.c_str() + 22), 1., 30.);
        else if (starts(l, "#EXT-X-MEDIA-SEQUENCE:")) number = std::atoll(l.c_str() + 22);
        else if (starts(l, "#EXTINF:")) length = std::atof(l.c_str() + 8);
        else if (starts(l, "#EXT-X-DISCONTINUITY") && !starts(l, "#EXT-X-DISCONTINUITY-")) cut = true;
        else if (starts(l, "#EXT-X-BYTERANGE:")) { error = "its parts lie in one file"; return false; }
        else if (starts(l, "#EXT-X-MAP:")) headUrl_ = beside(url_, field(l, "URI"));
        else if (starts(l, "#EXT-X-KEY:") && field(l, "METHOD") != "NONE") { error = "it is locked"; return false; }
        else if (l[0] != '#') { parts_.push_back({ number++, beside(url_, l), at, length, cut }); at += length; length = 0; cut = false; }
    }
    if (parts_.empty() && whole_) { error = "an empty list"; return false; }
    return true;
}
// Sound that lies in a list of its own can be bare AAC: a tag (ID3) in front of each part says when it is played, in the broadcast's own time
void Hls::unwrap() {
    const auto four = [&](size_t at, int bits) { uint32_t v = 0; for (size_t i = 0; i < 4; ++i) v = v << bits | uint8_t(body_[at + i]); return size_t(v); };
    while (body_.size() >= 10 && body_.compare(0, 3, "ID3") == 0) {
        const bool newer = body_[3] >= 4; const size_t end = std::min(body_.size(), 10 + four(6, 7)); size_t at = 10;
        while (at + 10 < end && body_[at]) {
            const size_t size = four(at + 4, newer ? 7 : 8), from = at + 10; if (size > end - from) break;
            static const char owner[] = "com.apple.streaming.transportStreamTimestamp";
            if (stamp_ < 0 && body_.compare(at, 4, "PRIV") == 0 && size >= sizeof(owner) + 8 && std::memcmp(body_.data() + from, owner, sizeof(owner)) == 0) stamp_ = double((uint64_t(four(from + sizeof(owner), 8)) << 32 | four(from + sizeof(owner) + 4, 8)) & 0x1ffffffffull) / 90000;
            at = from + size;
        }
        body_.erase(0, end);
    }
}
bool Hls::fill() {
    body_.clear(); at_ = 0; const auto from = std::chrono::steady_clock::now();
    while (!stop_) {
        for (const Part &p : parts_) if (p.number >= next_) {
            if (p.number > next_ && next_) logLine("hls: %lld parts are gone", static_cast<long long>(p.number - next_));
            const net::Reply a = get(p.url); if (stop_) return false;
            next_ = p.number + 1; if (!a.ok()) { logLine("hls: a part is missing (%d)", a.status); if (a.status == 403 || a.status == 401) return false; break; }
            body_ = a.body; unwrap(); if (body_.empty()) break; return true;
        }
        if (whole_ && (parts_.empty() || next_ > parts_.back().number)) return true;               // the end
        if (std::chrono::steady_clock::now() - from > std::chrono::seconds(45)) return false;
        for (int i = 0; i < int(target_ * 5) && !stop_; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));      // a quarter of a part
        std::string error; if (!stop_ && !list(error) && !stop_) { logLine("hls: %s", error.c_str()); if (error[0] == 't') return false; }
    }
    return false;
}
bool Hls::begin(double at, std::string &error) {
    if (!list(error)) return false;
    done_ = 0; at_ = 0; body_.clear(); next_ = 0; stamp_ = lies_ = -1; if (film_ && !whole_) { error = "it is still on"; return false; }
    if (whole_) { const Part *first = &parts_.back(); for (const Part &p : parts_) if (at < p.from + p.length) { first = &p; break; } next_ = first->number; if (film_) lies_ = first->from; }
    else if (!parts_.empty()) next_ = parts_[parts_.size() > 3 ? parts_.size() - 3 : 0].number;
    if (!headUrl_.empty()) { const net::Reply a = get(headUrl_); if (!a.ok()) { error = "its head is missing"; return false; } body_ = a.body; return true; }
    if (!fill()) { error = stop_ ? "stopped" : "nothing arrives"; return false; }
    return true;
}
int Hls::read(uint8_t *to, int count) {
    if (at_ >= body_.size()) { if (!fill()) return -1; if (body_.empty()) return 0; }
    const size_t n = std::min(size_t(count), body_.size() - at_); std::memcpy(to, body_.data() + at_, n); at_ += n; done_ += int64_t(n); return int(n);
}

}  // namespace vey
