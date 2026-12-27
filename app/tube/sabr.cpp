#include "sabr.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include "../retro.h"

namespace vey::sabr {

namespace {
void var(std::string &out, uint64_t v) { while (v >= 128) { out += char(128 | (v & 127)); v >>= 7; } out += char(v); }
void number(std::string &out, unsigned field, uint64_t v) { var(out, field * 8); var(out, v); }
void bytesOf(std::string &out, unsigned field, const std::string &v) { var(out, field * 8 + 2); var(out, v.size()); out += v; }
bool readVar(std::string_view &d, uint64_t &v) {
    v = 0; for (unsigned i = 0; i < 10 && !d.empty(); ++i) { const unsigned b = uint8_t(d.front()); d.remove_prefix(1); if (i == 9 && b > 1) return false; v |= uint64_t(b & 127) << (7 * i); if (b < 128) return true; } return false;
}
bool partVar(std::string_view &d, uint32_t &v) {       // the numbers between the parts are written another way
    if (d.empty()) return false;
    const unsigned b = uint8_t(d[0]), n = b < 128 ? 1 : b < 192 ? 2 : b < 224 ? 3 : b < 240 ? 4 : 5; if (d.size() < n) return false;
    unsigned bits = n == 5 ? 0 : 8 - n; v = b & ((1u << bits) - 1); for (unsigned i = 1; i < n; ++i) { v |= uint32_t(uint8_t(d[i])) << bits; bits += 8; }
    d.remove_prefix(n); return true;
}
struct Fields {
    struct Field { unsigned id; uint64_t n; std::string_view bytes; }; std::vector<Field> all;
    bool parse(std::string_view d) {
        while (!d.empty()) {
            uint64_t key = 0, n = 0; if (all.size() >= 128 || !readVar(d, key) || key < 8 || key > UINT32_MAX) return false;
            const unsigned kind = key & 7; std::string_view b;
            if (kind == 0) { if (!readVar(d, n)) return false; }
            else { uint64_t size = 0; if (kind == 2) { if (!readVar(d, size)) return false; } else if (kind == 1 || kind == 5) size = kind == 1 ? 8 : 4; else return false; if (size > d.size()) return false; b = d.substr(0, size); d.remove_prefix(size); }
            all.push_back({ unsigned(key >> 3), n, b });
        }
        return true;
    }
    uint64_t n(unsigned id, uint64_t other = 0) const { for (const Field &f : all) if (f.id == id) return f.n; return other; }
    std::string_view b(unsigned id) const { for (const Field &f : all) if (f.id == id) return f.bytes; return {}; }
};
std::string counted(std::string url, uint64_t n) {     // the question's number goes in the address
    const size_t q = url.find('?');
    for (size_t at = q; at != std::string::npos; at = url.find('&', at + 1)) if (url.compare(at + 1, 3, "rn=") == 0) { const size_t from = at + 4, end = url.find('&', from); return url.replace(from, end == std::string::npos ? end : end - from, std::to_string(n)); }
    return url + (q == std::string::npos ? "?rn=" : "&rn=") + std::to_string(n);
}
}  // namespace

bool google(const std::string &url) {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_TUBE")) if (url.compare(0, std::strlen(t), t) == 0) return true;
#endif
    const std::string end = ".googlevideo.com", host = net::hostOf(url); return url.compare(0, 8, "https://") == 0 && url.size() <= 16384 && url.find_first_of("\r\n\\# @") == std::string::npos && host.size() > end.size() && host.compare(host.size() - end.size(), end.size(), end) == 0;
}
std::string bytes(const std::string &text) {
    if (text.size() > 32768) return {};
    std::string out; unsigned bits = 0, v = 0;
    for (const char c : text) { if (c == '=') break; const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '-' || c == '+' ? 62 : c == '_' || c == '/' ? 63 : -1; if (d < 0) return {}; v = v << 6 | unsigned(d); bits += 6; if (bits >= 8) { bits -= 8; out += char(v >> bits); } }
    return out;
}
std::string format(unsigned tag, const std::string &modified, const std::string &tags) {
    std::string out; number(out, 1, tag); if (!modified.empty() && modified.size() <= 18 && modified.find_first_not_of("0123456789") == std::string::npos) if (const uint64_t v = std::strtoull(modified.c_str(), nullptr, 10)) number(out, 2, v);
    if (!tags.empty() && tags.size() < 2048) bytesOf(out, 3, tags);
    return out;
}

std::string Pieces::question() const {
    std::string out, state, client, context; const bool s = sound_; const std::string &mine = s ? track_.sound : track_.picture;
    number(state, 68, 0); var(state, 35 * 8 + 5); state.append("\0\0\x80\x3f", 4);      // (the speed it is played at: 1)
    number(state, 28, next_); number(state, 22, 0); number(state, 23, s ? track_.soundBitrate : track_.bitrate); number(state, 46, 0); number(state, 40, s ? 1 : 2); if (!s) { number(state, 16, track_.height); number(state, 21, track_.height); }
    bytesOf(out, 1, state); if (begun_ || last_.valid) bytesOf(out, 2, mine);
    if (last_.valid) {                                 // what is here already
        const Place &from = first_.valid ? first_ : last_; const uint64_t ms = last_.start + last_.length - from.start; std::string range, ticks; bytesOf(range, 1, mine); number(range, 2, from.start); number(range, 3, ms); number(range, 4, from.number); number(range, 5, last_.number);
        number(ticks, 1, from.start); number(ticks, 2, ms); number(ticks, 3, 1000); bytesOf(range, 6, ticks); bytesOf(out, 3, range);
    }
    bytesOf(out, 5, track_.config); bytesOf(out, 16, track_.sound); bytesOf(out, 17, track_.picture);
    number(client, 16, track_.client); bytesOf(client, 17, track_.version); bytesOf(context, 1, client); if (!cookie_.empty()) bytesOf(context, 3, cookie_);
    bytesOf(out, 19, context); return out;
}

bool Pieces::answer(std::string_view body) {
    struct Segment { uint32_t id; bool head, ended, wanted; uint64_t size, expected; Place at; std::vector<std::string_view> chunks; }; std::vector<Segment> segments; const unsigned tag = sound_ ? track_.soundTag : track_.pictureTag; unsigned parts = 0;
    const auto no = [&](const char *w, unsigned n = 0) { refused_ = true; error_ = std::string("YouTube: ") + w + (n ? " " + std::to_string(n) : ""); return false; };
    wait_ = 0;
    while (!body.empty()) {
        uint32_t type, size; if (++parts > 8192 || !partVar(body, type) || !partVar(body, size) || size > body.size()) return no("an answer that was cut off");
        std::string_view p = body.substr(0, size); body.remove_prefix(size);
        if (type == 21 || type == 22) {
            uint32_t id; if (!partVar(p, id)) return no("a broken piece");
            const auto at = std::find_if(segments.rbegin(), segments.rend(), [&](const Segment &s) { return s.id == id && !s.ended; }); if (at == segments.rend()) return no("a piece of nothing");
            if (type == 22) { at->ended = true; if (at->wanted && at->expected && at->size != at->expected) return no("a piece that is not whole"); } else if (at->wanted) { at->size += p.size(); at->chunks.push_back(p); }
            continue;
        }
        if (type == 62) { ended_ = true; continue; }
        if (type == 44 || type == 46) return no("the server refused", type);
        if (type != 20 && type != 35 && type != 42 && type != 43 && type != 58) continue;
        Fields f; if (p.size() > 65536 || !f.parse(p)) return no("a broken part", type);
        if (type == 43) { const std::string to(f.b(1)); if (!google(to)) return no("sent elsewhere"); url_ = to; moved_ = true; }
        if (type == 58 && f.n(1) == 2) unsure_ = true;
        if (type == 58 && f.n(1) > 2) return no("asks for proof that this is its own app", unsigned(f.n(1)));
        if (type == 35) { if (f.b(7).size() > 8192) return no("a broken part", type); if (!f.b(7).empty()) cookie_ = std::string(f.b(7)); wait_ = std::min<uint64_t>(f.n(4), 30000); }
        if (type == 42) { Fields x; if (x.parse(f.b(2)) && x.n(1) == tag) if (const uint64_t end = f.n(4, UINT64_MAX); end <= INT32_MAX) lastNumber_ = end; }
        if (type == 20) {
            Fields x, t; if (segments.size() >= 64 || f.n(1, UINT64_MAX) > UINT32_MAX || !x.parse(f.b(13)) || !t.parse(f.b(15))) return no("a broken head");
            const uint64_t scale = t.n(3); const auto ms = [&](unsigned k) { const uint64_t v = t.n(k); return scale && v <= UINT64_MAX / 1000 ? v * 1000 / scale : 0; };
            Segment s{ uint32_t(f.n(1)), f.n(8) != 0, false, x.n(1, f.n(3)) == tag && (f.b(2).empty() || f.b(2) == track_.video), 0, f.n(14), { f.n(11, ms(1)), f.n(12, ms(2)), f.n(9, UINT64_MAX), true }, {} };
            if (s.wanted && !s.head && (s.at.number > INT32_MAX || !s.at.length || s.at.length > 60000 || s.at.start > INT64_MAX / 1000)) return no("a piece without a place");
            segments.push_back(std::move(s));
        }
    }
    for (const Segment &s : segments) {
        if (!s.wanted) continue;
        if (!s.ended || !s.size) return no("a piece that is not whole");
        if (s.head) { if (begun_) continue; begun_ = true; }
        else {
            if (last_.valid && s.at.number <= last_.number) continue;
            if (!begun_ || (last_.valid && s.at.number != last_.number + 1)) return no("a piece is missing");
            if (!first_.valid) first_ = s.at;
            last_ = s.at; next_ = last_.start + last_.length;
        }
        for (const std::string_view c : s.chunks) if (!c.empty()) chunks_.push_back(c);
    }
    if (last_.valid && last_.number == lastNumber_) ended_ = true;
    return true;
}

bool Pieces::fill() {
    chunks_.clear(); chunk_ = 0;
    for (int i = 0; i < 6 && !stop_; ++i) {
        if (ended_) return true;
        net::Request r; r.url = counted(url_, asked_++); r.post = true; r.body = question(); r.headers = { "Content-Type: application/x-protobuf", "Accept: application/vnd.yt-ump", "User-Agent: " + track_.agent }; r.seconds = 20; r.stop = &stop_; r.line = &line_;
        net::Reply a = net::fetch(r); if (stop_) return false;
        if (a.status == 0 && i < 4) { std::this_thread::sleep_for(std::chrono::milliseconds(300 * (i + 1))); continue; }        // (the network)
        if (!a.ok()) { refused_ = a.status >= 400 && a.status < 500; error_ = a.status ? "YouTube answered " + std::to_string(a.status) : a.error; logLine("tube: %s: %s", sound_ ? "sound" : "picture", error_.c_str()); return false; }
        moved_ = false; body_ = std::move(a.body); if (!answer(body_)) { chunks_.clear(); logLine("tube: %s: %s", sound_ ? "sound" : "picture", error_.c_str()); return false; }
        if (!chunks_.empty()) return true;
        if (!ended_ && !moved_) for (uint64_t w = std::clamp<uint64_t>(wait_, 100, 5000); w && !stop_;) { const uint64_t n = std::min<uint64_t>(w, 50); std::this_thread::sleep_for(std::chrono::milliseconds(n)); w -= n; }
    }
    if (!stop_) { error_ = "YouTube sends nothing"; refused_ = unsure_.load(); }
    return false;
}
bool Pieces::begin(double at, std::string &error) {
    if (!google(track_.url)) { error = "YouTube: no server"; return false; }
    if (begun_ && !done_ && !chunks_.empty() && at == from_) return true;             // (it was tried just now)
    from_ = at;
    if (url_.empty()) url_ = track_.url;
    chunks_.clear(); chunk_ = 0; done_ = 0; first_ = last_ = {}; next_ = uint64_t(std::max(0., at) * 1000); begun_ = ended_ = false; error_.clear();
    if (!fill()) { error = error_.empty() ? "stopped" : error_; return false; }
    return true;
}
int Pieces::read(uint8_t *to, int count) {
    if (count <= 0) return 0;
    while (chunk_ == chunks_.size()) { if (stop_) return -1; if (ended_) return 0; if (!fill()) return -1; }
    int n = 0; while (n < count && chunk_ < chunks_.size()) { std::string_view &c = chunks_[chunk_]; const size_t k = std::min(c.size(), size_t(count - n)); std::memcpy(to + n, c.data(), k); n += int(k); c.remove_prefix(k); if (c.empty()) ++chunk_; }
    done_ += n; return n;
}

}  // namespace vey::sabr
