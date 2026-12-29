#include "net.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <curl/curl.h>
#include "../../external/tinygltf/json.hpp"
#include "../retro.h"

#if !defined(PS5_HOST_REFERENCE)
extern "C" {
#include "../../installer/dns_fallback.h"
int sceNetInit(void);
int sceNetCtlInit(void);
int sceNetCtlGetInfo(int code, void *info);
int sceNetPoolCreate(const char *name, int size, int flags);
int sceNetResolverCreate(const char *name, int pool, int flags);
int sceNetResolverStartNtoa(int id, const char *host, uint32_t *address, int microseconds, int again, int flags);
int sceNetResolverDestroy(int id);
// curl asks for these two, which a title does not have. It manages without: it only uses the pipe to wake itself up from another thread.
__attribute__((visibility("hidden"))) unsigned if_nametoindex(const char *) { return 0; }
__attribute__((visibility("hidden"))) int pipe2(int *, int) { errno = ENOSYS; return -1; }
}
#endif

namespace vey::net {

namespace {
std::string trusted;
#if defined(PS5_HOST_REFERENCE)
void begin() {}
std::string lookUp(const std::string &) { return {}; }                                  // (the PC has its own way)
#else
int pool = -1;
void begin() { sceNetInit(); sceNetCtlInit(); pool = sceNetPoolCreate("veyamux", 32 * 1024, 0); if (pool < 0) logLine("network: no memory for looking up names (%08x)", unsigned(pool)); }
bool ask(const char *server, const std::string &host, uint32_t *found) {
    sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(53);
    if (inet_pton(AF_INET, server, &to.sin_addr) != 1 || to.sin_addr.s_addr == 0) return false;
    const int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return false;
    const timeval wait = { 3, 0 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    static std::atomic<uint32_t> counter{ 0 }; unsigned char packet[DNS_FALLBACK_MAX_PACKET]; bool ok = false;
    for (int i = 0; i < 2 && !ok; ++i) {
        const uint16_t id = uint16_t(uint32_t(time(nullptr)) * 2654435761u ^ ++counter * 40503u); const size_t n = dns_build_query(host.c_str(), id, packet, sizeof(packet));
        if (!n || connect(s, reinterpret_cast<sockaddr *>(&to), sizeof(to)) != 0 || send(s, packet, n, 0) != ssize_t(n)) break;
        const ssize_t got = recv(s, packet, sizeof(packet), 0); ok = got > 0 && dns_parse_a_response(packet, size_t(got), id, found) == 0;
    }
    ::close(s); return ok && *found != 0;
}
// A name's address: from the console, else from the servers in its network settings, asked directly. "": an address already, or unknown.
std::string lookUp(const std::string &host) {
    in_addr address{}; if (host.empty() || inet_pton(AF_INET, host.c_str(), &address) == 1 || host.find(':') != std::string::npos) return {};
    static std::mutex m; static std::vector<std::pair<std::string, std::pair<uint32_t, std::chrono::steady_clock::time_point>>> known; const auto now = std::chrono::steady_clock::now();
    { std::lock_guard l(m); for (const auto &k : known) if (k.first == host && now - k.second.second < std::chrono::minutes(5)) address.s_addr = k.second.first; }
    if (!address.s_addr) {
        if (const int id = pool < 0 ? -1 : sceNetResolverCreate("veyamux", pool, 0); id >= 0) { if (sceNetResolverStartNtoa(id, host.c_str(), &address.s_addr, 5000000, 2, 0) != 0) address.s_addr = 0; sceNetResolverDestroy(id); }
        for (int i = 0; i < 2 && !address.s_addr; ++i) { char own[256] = {}; if (sceNetCtlGetInfo(17 + i, own) == 0) { own[255] = 0; ask(own, host, &address.s_addr); } }
        if (!address.s_addr) { logLine("network: %s was not found", host.c_str()); return {}; }
        std::lock_guard l(m); known.erase(std::remove_if(known.begin(), known.end(), [&](const auto &k) { return k.first == host; }), known.end()); known.push_back({ host, { address.s_addr, now } });
    }
    char text[INET_ADDRSTRLEN] = ""; inet_ntop(AF_INET, &address, text, sizeof(text)); return text;
}
#endif

curl_socket_t openSocket(void *, curlsocktype, curl_sockaddr *a) { const curl_socket_t s = socket(a->family, a->socktype, a->protocol); if (s != CURL_SOCKET_BAD) dontWait(s); return s; }
int along(void *stop, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return stop && static_cast<const std::atomic<bool> *>(stop)->load(); }
size_t keep(char *data, size_t one, size_t count, void *to) { auto &s = *static_cast<std::string *>(to); if (s.size() + one * count > (size_t(64) << 20)) return 0; s.append(data, one * count); return one * count; }

struct Call {                                          // what every request has in common
    Line *kept; CURL *c; curl_slist *list = nullptr, *at = nullptr; char error[CURL_ERROR_SIZE] = "";
    Call(const std::string &url, const std::vector<std::string> &headers, const std::atomic<bool> *stop, Line *line = nullptr) : kept(line), c(line && line->curl ? line->curl : curl_easy_init()) {
        if (!c) return;
        if (kept) { kept->curl = c; curl_easy_reset(c); if (kept->cookies) curl_easy_setopt(c, CURLOPT_COOKIEFILE, ""); }
        for (const std::string &h : headers) list = curl_slist_append(list, h.c_str());
        // (an access key is for this server only, and headers follow along: so no answer from elsewhere is asked for)
        const bool plain = std::all_of(headers.begin(), headers.end(), [](const std::string &h) { return h.compare(0, 11, "User-Agent:") == 0 || h.compare(0, 6, "Range:") == 0; });
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, plain ? 1L : 0L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(c, CURLOPT_URL, url.c_str()); curl_easy_setopt(c, CURLOPT_HTTPHEADER, list); curl_easy_setopt(c, CURLOPT_USERAGENT, "VeyAmux");
        curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https"); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https"); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_CAINFO, trusted.c_str()); curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L); curl_easy_setopt(c, CURLOPT_ERRORBUFFER, error);
        curl_easy_setopt(c, CURLOPT_OPENSOCKETFUNCTION, openSocket); curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, along); curl_easy_setopt(c, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool> *>(stop));
        const std::string host = hostOf(url), address = lookUp(host);
        if (!address.empty()) { const std::string server = serverOf(url); const std::string port = server.substr(server.rfind(':') + 1); at = curl_slist_append(at, (host + ":" + port + ":" + address).c_str()); curl_easy_setopt(c, CURLOPT_RESOLVE, at); }
    }
    ~Call() { if (c && kept) curl_easy_reset(c); else if (c) curl_easy_cleanup(c); curl_slist_free_all(list); curl_slist_free_all(at); }
    Call(const Call &) = delete; Call &operator=(const Call &) = delete;
    std::string why(CURLcode e) const { return error[0] ? error : curl_easy_strerror(e); }
};
}  // namespace
Line::~Line() { if (curl) curl_easy_cleanup(static_cast<CURL *>(curl)); }

#if defined(PS5_HOST_REFERENCE)
void dontWait(int s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK); }
std::string here() { return "127.0.0.1"; }
#else
// The console's title sockets only take this one as "do not wait" (fcntl and ioctl are refused).
void dontWait(int s) { const int on = 1; setsockopt(s, SOL_SOCKET, 0x1200, &on, sizeof(on)); }
std::string here() { char own[256] = {}; if (sceNetCtlGetInfo(14, own) != 0) return {}; own[255] = 0; return own; }
#endif
bool address(const std::string &host, int port, sockaddr_in &out) {
    out = {}; out.sin_family = AF_INET; out.sin_port = htons(uint16_t(port)); const std::string found = lookUp(host);
    if (inet_pton(AF_INET, (found.empty() ? host : found).c_str(), &out.sin_addr) == 1) return true;
#if defined(PS5_HOST_REFERENCE)
    addrinfo hints{}, *a = nullptr; hints.ai_family = AF_INET; if (getaddrinfo(host.c_str(), nullptr, &hints, &a) == 0 && a) { out.sin_addr = reinterpret_cast<sockaddr_in *>(a->ai_addr)->sin_addr; freeaddrinfo(a); return true; }
#endif
    return false;
}

void start(const std::string &certificates) { static std::once_flag once; std::call_once(once, [&] { trusted = certificates; begin(); curl_global_init(CURL_GLOBAL_DEFAULT); }); }

std::string escape(const std::string &text) {
    std::string out; static const char *const hex = "0123456789ABCDEF";
    for (const unsigned char c : text) if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out += char(c); else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    return out;
}
std::string serverOf(const std::string &url) {
    const size_t scheme = url.find("://"); if (scheme == std::string::npos) return {};
    std::string s = url.substr(0, url.find_first_of("/?#", scheme + 3)); if (const size_t user = s.find('@'); user != std::string::npos) s.erase(scheme + 3, user - scheme - 2);
    const size_t port = s.rfind(':'), v6 = s.rfind(']'); if (port == scheme || (v6 != std::string::npos && port < v6)) s += s.compare(0, 6, "https:") == 0 ? ":443" : ":80";
    return s;
}
std::string hostOf(const std::string &url) { std::string s = serverOf(url); if (s.empty()) return s; s.erase(0, s.find("://") + 3); return s.substr(0, s.rfind(':')); }

Reply fetch(const Request &r) {
    Reply out; Call call(r.url, r.headers, r.stop, r.line); if (!call.c) { out.error = "no memory"; return out; }
    curl_easy_setopt(call.c, CURLOPT_WRITEFUNCTION, keep); curl_easy_setopt(call.c, CURLOPT_WRITEDATA, &out.body); curl_easy_setopt(call.c, CURLOPT_CONNECTTIMEOUT, long(std::min(r.seconds, 10))); curl_easy_setopt(call.c, CURLOPT_TIMEOUT, long(r.seconds));
    if (r.post) { curl_easy_setopt(call.c, CURLOPT_POST, 1L); curl_easy_setopt(call.c, CURLOPT_POSTFIELDS, r.body.c_str()); curl_easy_setopt(call.c, CURLOPT_POSTFIELDSIZE, long(r.body.size())); }
    if (r.gone) curl_easy_setopt(call.c, CURLOPT_CUSTOMREQUEST, "DELETE");
    if (!r.only.empty()) {
        curl_easy_setopt(call.c, CURLOPT_FOLLOWLOCATION, 0L); curl_easy_setopt(call.c, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(call.c, CURLOPT_SSL_VERIFYHOST, 0L); curl_easy_setopt(call.c, CURLOPT_FORBID_REUSE, 1L);
        curl_blob c{ const_cast<char *>(r.certificate.c_str()), r.certificate.size() + 1, CURL_BLOB_COPY }, k{ const_cast<char *>(r.key.c_str()), r.key.size() + 1, CURL_BLOB_COPY };
        if (curl_easy_setopt(call.c, CURLOPT_PINNEDPUBLICKEY, r.only.c_str()) != CURLE_OK || curl_easy_setopt(call.c, CURLOPT_SSLCERT_BLOB, &c) != CURLE_OK || curl_easy_setopt(call.c, CURLOPT_SSLKEY_BLOB, &k) != CURLE_OK) { out.error = "no way to know the PC"; return out; }
    }
    const CURLcode e = curl_easy_perform(call.c); long status = 0; curl_easy_getinfo(call.c, CURLINFO_RESPONSE_CODE, &status);
    if (e == CURLE_OK) out.status = int(status); else { out.error = call.why(e); out.body.clear(); if (e != CURLE_ABORTED_BY_CALLBACK) logLine("network: %s: curl %d %s", hostOf(r.url).c_str(), int(e), curl_easy_strerror(e)); }
    return out;
}

bool Talk::open(const std::string &server, const std::atomic<bool> *stop) {
    close(); static const std::vector<std::string> none; Call *k = new Call(server, none, stop); call_ = k; if (!k->c) { close(); return false; }
    curl_easy_setopt(k->c, CURLOPT_CONNECT_ONLY, 1L); curl_easy_setopt(k->c, CURLOPT_SSL_ENABLE_ALPN, 0L); curl_easy_setopt(k->c, CURLOPT_CONNECTTIMEOUT, 10L); curl_easy_setopt(k->c, CURLOPT_TCP_KEEPALIVE, 1L);
    const CURLcode e = curl_easy_perform(k->c); if (e == CURLE_OK) return true;
    if (!stop || !*stop) logLine("network: %s: %s", hostOf(server).c_str(), k->why(e).c_str());
    close(); return false;
}
bool Talk::say(const std::string &text) {
    Call *k = static_cast<Call *>(call_); size_t at = 0;
    for (int i = 0; k && i < 200 && at < text.size(); ++i) { size_t n = 0; const CURLcode e = curl_easy_send(k->c, text.data() + at, text.size() - at, &n); if (e == CURLE_OK) at += n; else if (e == CURLE_AGAIN) std::this_thread::sleep_for(std::chrono::milliseconds(10)); else return false; }
    return k && at == text.size();
}
int Talk::hear(std::string &out) {
    Call *k = static_cast<Call *>(call_); char b[4096]; size_t n = 0; if (!k) return -1;
    const CURLcode e = curl_easy_recv(k->c, b, sizeof(b), &n); if (e == CURLE_AGAIN) return 0; if (e != CURLE_OK || !n) return -1;
    out.append(b, n); return int(n);
}
void Talk::close() { delete static_cast<Call *>(call_); call_ = nullptr; }

std::vector<Found> findJellyfin(double seconds) {
    std::vector<Found> out; const int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return out;
    const int on = 1; setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)); const timeval wait = { 0, 200000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(7359); to.sin_addr.s_addr = INADDR_BROADCAST; static const char question[] = "Who is JellyfinServer?";
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_JELLYFIN")) inet_pton(AF_INET, t, &to.sin_addr);
#endif
    const auto from = std::chrono::steady_clock::now(); int sent = 0;
    for (double t = 0; t < seconds; t = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count()) {
        if (sent < 3 && t >= seconds * sent / 4) { if (sendto(s, question, sizeof(question) - 1, 0, reinterpret_cast<sockaddr *>(&to), sizeof(to)) < 0 && !sent) logLine("network: no search for servers (errno %d)", errno); ++sent; }
        char answer[2048]; const ssize_t n = recv(s, answer, sizeof(answer), 0); if (n <= 0) continue;
        const auto j = nlohmann::json::parse(answer, answer + n, nullptr, false); if (!j.is_object()) continue;
        const auto text = [&](const char *key) { const auto i = j.find(key); return i != j.end() && i->is_string() ? i->get<std::string>() : std::string(); };
        const Found f{ text("Name"), text("Address") }; if (f.url.compare(0, 4, "http") == 0 && std::none_of(out.begin(), out.end(), [&](const Found &o) { return o.url == f.url; })) out.push_back(f);
    }
    ::close(s); return out;
}

// ---- a file on a server

static constexpr int64_t kSmall = 512 << 10;
bool File::open(const std::string &url, const std::vector<std::string> &headers, std::string &error, int64_t piece, size_t room) {
    close(); piece_ = piece; now_ = std::min(piece, kSmall); room_ = room; url_ = url; headers_ = headers; ring_.resize(room_); size_ = -1; tail_ = head_ = from_ = 0; at_ = 0; stop_ = refused_ = false; ranges_ = answered_ = restart_ = done_ = failed_ = false; error_.clear();
    thread_ = std::thread([this] { run(); });
    std::unique_lock l(m_); cv_.wait(l, [&] { return answered_ || failed_ || stop_; });
    if (failed_ || stop_) { error = error_.empty() ? "stopped" : error_; l.unlock(); close(); return false; }
    return true;
}
void File::stop() { { std::lock_guard l(m_); stop_ = true; } cv_.notify_all(); }
void File::close() { stop(); if (thread_.joinable()) thread_.join(); ring_.clear(); ring_.shrink_to_fit(); }

size_t File::header(char *data, size_t one, size_t count, void *self) {
    File &f = *static_cast<File *>(self); const std::string h(data, one * count); std::lock_guard l(f.m_);
    if (h.compare(0, 5, "HTTP/") == 0) { const size_t at = h.find(' '); f.status_ = at == std::string::npos ? 0 : std::atoi(h.c_str() + at); }
    const auto is = [&](const char *name) { return h.size() > std::strlen(name) && strncasecmp(h.c_str(), name, std::strlen(name)) == 0; };
    if (is("content-range:")) { const size_t slash = h.find('/'); if (slash != std::string::npos && std::isdigit(uint8_t(h[slash + 1]))) f.size_ = std::atoll(h.c_str() + slash + 1); }
    else if (is("content-length:") && f.status_ == 200) f.size_ = std::atoll(h.c_str() + 15);
    else if (h == "\r\n" && (f.status_ == 206 || f.status_ == 200)) { f.ranges_ = f.status_ == 206; if (f.from_ == 0 || f.status_ == 206) { f.answered_ = true; f.cv_.notify_all(); } }
    return one * count;
}
size_t File::arrived(char *data, size_t one, size_t count, void *self) {
    File &f = *static_cast<File *>(self); size_t left = one * count; const uint8_t *p = reinterpret_cast<const uint8_t *>(data);
    std::unique_lock l(f.m_); if (f.status_ != 206 && !(f.status_ == 200 && f.from_ == 0)) return 0;
    while (left) {
        // room: what was read long ago gives way
        f.cv_.wait(l, [&] { if (f.stop_ || f.restart_) return true; f.tail_ = std::max(f.tail_, std::min(f.at_.load() - int64_t(f.room_ / 8), f.head_)); return f.head_ - f.tail_ < int64_t(f.room_); });
        if (f.stop_ || f.restart_) return 0;
        const size_t at = size_t(f.head_ % int64_t(f.room_)), n = std::min({ left, f.room_ - at, size_t(int64_t(f.room_) - (f.head_ - f.tail_)) });
        std::memcpy(f.ring_.data() + at, p, n); p += n; left -= n; f.head_ += int64_t(n); f.cv_.notify_all();
    }
    return one * count;
}
void File::run() {
    int tries = 0; Line line;                          // (the pieces come over the same connection)
    for (;;) {
        std::unique_lock l(m_); cv_.wait(l, [&] { return stop_ || restart_ || !done_; }); if (stop_) return;
        if (restart_) { restart_ = done_ = false; tail_ = head_ = at_; tries = 0; }
        from_ = head_; const int64_t from = from_; status_ = 0; l.unlock();
        if (size_ >= 0 && from >= size_) { l.lock(); done_ = true; cv_.notify_all(); continue; }
        Call call(url_, headers_, &stop_, &line); CURLcode e = CURLE_OUT_OF_MEMORY;
        if (call.c) {
            curl_easy_setopt(call.c, CURLOPT_RANGE, (std::to_string(from) + "-" + (piece_ ? std::to_string(from + now_ - 1) : "")).c_str()); curl_easy_setopt(call.c, CURLOPT_WRITEFUNCTION, arrived); curl_easy_setopt(call.c, CURLOPT_WRITEDATA, this); curl_easy_setopt(call.c, CURLOPT_HEADERFUNCTION, header); curl_easy_setopt(call.c, CURLOPT_HEADERDATA, this);
            curl_easy_setopt(call.c, CURLOPT_BUFFERSIZE, 256L << 10); curl_easy_setopt(call.c, CURLOPT_CONNECTTIMEOUT, 10L); curl_easy_setopt(call.c, CURLOPT_TCP_KEEPALIVE, 1L);
            // (no limit on the time a film takes: a pause can be long. A connection that is dead ends in an error, and is made again)
            e = curl_easy_perform(call.c);
        }
        l.lock(); if (stop_) return;
        if (restart_) continue;
        if (e == CURLE_OK && (status_ == 206 || status_ == 200) && (size_ < 0 || head_ >= size_)) { done_ = true; if (size_ < 0) size_ = head_; cv_.notify_all(); continue; }
        if (head_ > from) tries = 0;
        if (piece_ && e == CURLE_OK && status_ == 206 && head_ > from) { now_ = std::min(now_ * 2, piece_); continue; }       // (the next piece, a larger one)
        if (piece_ && status_ == 403 && now_ > kSmall) { logLine("network: %s: no more than %lld KB at a time", hostOf(url_).c_str(), static_cast<long long>(now_ >> 11)); piece_ = now_ / 2; now_ = kSmall; continue; }
        const bool refused = status_ >= 400 && status_ < 500;
        if (refused || ++tries > 5 || (!ranges_ && head_ > 0)) { error_ = status_ >= 400 ? "the server answered " + std::to_string(status_) : call.why(e); logLine("network: %s: %s", hostOf(url_).c_str(), error_.c_str()); refused_ = refused; failed_ = done_ = true; cv_.notify_all(); continue; }
        cv_.wait_for(l, std::chrono::milliseconds(300 * tries), [&] { return stop_ || restart_; });
    }
}
int File::read(uint8_t *to, int count) {
    std::unique_lock l(m_); const int64_t at = at_;
    cv_.wait(l, [&] { return stop_ || (!restart_ && (head_ > at || done_)); });
    if (stop_) return -1;
    if (head_ <= at) return failed_ ? -1 : 0;
    const size_t in = size_t(at % int64_t(room_)); const int n = int(std::min({ int64_t(count), head_ - at, int64_t(room_ - in) }));
    std::memcpy(to, ring_.data() + in, size_t(n)); at_ = at + n; cv_.notify_all(); return n;
}
bool File::seek(int64_t to) {
    std::lock_guard l(m_); if (to < 0 || (size_ >= 0 && to > size_)) return false;
    // near ahead: what is on its way anyway is waited for
    if (to >= tail_ && !restart_ && !failed_ && to <= head_ + (done_ ? 0 : int64_t(1) << 20)) { at_ = to; cv_.notify_all(); return true; }
    if (!ranges_) return false;
    at_ = to; restart_ = true; failed_ = false; cv_.notify_all(); return true;
}

}  // namespace vey::net
