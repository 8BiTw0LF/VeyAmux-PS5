// VeyAmux for PS5: netplay for retro games (see netplay.h; from VeyAmux for Linux, src/RetroNetplay.cpp).
#include "netplay.h"

#include "media/net.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>

namespace vey {

namespace {
constexpr uint32_t kMagic = 0x504e5856;     // "VXNP"
constexpr uint32_t kVersion = 1;
constexpr size_t kMaxMsg = 96u << 20;       // a state of a big console
constexpr int kCrcEvery = 120;
constexpr size_t kMaxHello = 4096;          // before the other side has said a valid hello
constexpr size_t kMaxToHost = 64u << 10;    // the one who joined only sends controllers and short messages
constexpr uint32_t kMaxAhead = 600;         // controllers for frames further away than this are not kept
constexpr int kHelloMs = 5000;              // the host gives a connection this long to become a player
constexpr int kStallMs = 10000;             // no controller from the other side for this long: the game goes on alone

int64_t nowNs() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void put32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i))); }
void put64(std::vector<uint8_t>& v, uint64_t x) { for (int i = 0; i < 8; ++i) v.push_back(uint8_t(x >> (8 * i))); }
uint32_t get32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint64_t get64(const uint8_t* p) { return uint64_t(get32(p)) | uint64_t(get32(p + 4)) << 32; }
void nonBlocking(int fd) { net::dontWait(fd); }
void noDelay(int fd) { int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); }
}

uint32_t Netplay::crc32(const uint8_t* p, size_t n, uint32_t crc) {
    static uint32_t table[256];
    static bool init = [] {
        for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        return true;
    }();
    (void)init;
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xff] ^ (crc >> 8);
    return ~crc;
}

bool Netplay::host(int port, std::string& error) {
    stop();
    listen_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_ < 0) { error = std::strerror(errno); return false; }
    const int one = 1;
    setsockopt(listen_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(port)); a.sin_addr.s_addr = INADDR_ANY;
    if (::bind(listen_, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0 || ::listen(listen_, 1) < 0) { error = std::strerror(errno); ::close(listen_); listen_ = -1; return false; }
    nonBlocking(listen_);
    sockaddr_in got{}; socklen_t gl = sizeof got;
    getsockname(listen_, reinterpret_cast<sockaddr*>(&got), &gl);
    port_ = ntohs(got.sin_port);
    isHost_ = true;
    state_ = Waiting;
    return true;
}

bool Netplay::join(const std::string& host, int port, std::string& error) {
    stop();
    sockaddr_in to{};
    if (!net::address(host, port, to)) { error = host; return false; }
    sock_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock_ >= 0) nonBlocking(sock_);
    if (sock_ < 0 || (::connect(sock_, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0 && errno != EINPROGRESS)) { error = std::strerror(errno); if (sock_ >= 0) ::close(sock_); sock_ = -1; return false; }
    noDelay(sock_);
    isHost_ = false;
    port_ = port;
    state_ = Connecting;
    return true;
}

void Netplay::stop(const std::string& why) {
    if (sock_ >= 0 && connected_ && send(Bye, {}) && ::shutdown(sock_, SHUT_WR) == 0) {     // (closed with something unread, the other side would only see a broken connection)
        uint8_t rest[4096]; pollfd p{sock_, POLLIN, 0};
        for (const int64_t until = nowNs() + 250'000'000; nowNs() < until && ::poll(&p, 1, 50) >= 0;) if (p.revents) { const ssize_t n = ::recv(sock_, rest, sizeof rest, 0); if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) break; }
    }
    if (sock_ >= 0) ::close(sock_);
    if (listen_ >= 0) ::close(listen_);
    sock_ = listen_ = -1;
    connected_ = helloSent_ = helloOk_ = false;
    pingSent_ = 0;
    state_ = Off; ping_ = 0; delay_ = 0; port_ = 0;
    in_.clear(); inputs_.clear(); have_.clear(); ran_.clear(); myCrc_.clear(); hostCrc_.clear();
    pendingState_ = resyncAsked_ = sendStateNext_ = false; pendingBytes_.clear();
    frame_ = 0;
    lastReject_ = why;
}

bool Netplay::send(Msg type, const std::vector<uint8_t>& payload) {
    if (sock_ < 0) return false;
    std::vector<uint8_t> m;
    m.reserve(payload.size() + 5);
    m.push_back(type);
    put32(m, uint32_t(payload.size()));
    m.insert(m.end(), payload.begin(), payload.end());
    size_t off = 0;
    const int64_t until = nowNs() + int64_t(kStallMs) * 1000000;
    while (off < m.size()) {   // (a state is big: the socket takes it in parts)
        const ssize_t n = ::send(sock_, m.data() + off, m.size() - off, MSG_NOSIGNAL);
        if (n > 0) { off += size_t(n); continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) && nowNs() < until) {
            pollfd p{sock_, POLLOUT, 0}; ::poll(&p, 1, 50); continue;
        }
        return false;
    }
    return true;
}

// The host lets go of a connection that is not (or not yet) a player, and waits for the next one.
void Netplay::drop() {
    if (sock_ >= 0) ::close(sock_);
    sock_ = -1;
    connected_ = helloOk_ = false;
    pingSent_ = 0;
    in_.clear();
    state_ = Waiting;
}

void Netplay::begin(int delay) {
    delay_ = delay;
    frame_ = 0;
    inputs_.clear(); have_.clear(); ran_.clear(); myCrc_.clear(); hostCrc_.clear();
    for (int f = 0; f < delay; ++f) { inputs_[uint32_t(f)] = NetInput{}; have_[uint32_t(f)] = 3; }   // the first frames: nothing pressed
    state_ = Playing;
}

void Netplay::sendState(Hooks& h) {
    std::vector<uint8_t> st;
    if (!h.serialize || !h.serialize(st)) { stop(); if (h.say) h.say(tr::netNoState, ""); return; }
    std::vector<uint8_t> p;
    p.reserve(st.size() + 4);
    put32(p, frame_);
    p.insert(p.end(), st.begin(), st.end());
    send(StateMsg, p);
}

void Netplay::applyState(Hooks& h, uint32_t frame, std::vector<uint8_t>&& st) {
    if (frame > frame_) { pendingState_ = true; pendingFrame_ = frame; pendingBytes_ = std::move(st); return; }   // later
    if (!h.unserialize || !h.unserialize(st)) { if (h.say) h.say(tr::netNoState, ""); return; }
    // the frames since then, again (silently), with the controllers they had
    for (auto& [f, in] : ran_) if (f >= frame && f < frame_ && h.runSilent) h.runSilent(in);
    resyncAsked_ = false;
    for (auto it = myCrc_.begin(); it != myCrc_.end();) it = it->first >= frame ? myCrc_.erase(it) : std::next(it);
}

void Netplay::handle(Hooks& h, Msg type, const std::vector<uint8_t>& p) {
    // Nothing but a hello counts until the host has checked it: anyone on the network can connect to the port.
    if (isHost_ && !helloOk_ && type != Hello) { drop(); return; }
    switch (type) {
    case Hello: {
        if (!isHost_ || helloOk_) return;
        if (p.size() < 22) { drop(); return; }
        const uint32_t magic = get32(p.data()), ver = get32(p.data() + 4);
        const uint64_t size = get64(p.data() + 8);
        const uint32_t crc = get32(p.data() + 16);
        const size_t cl = size_t(p[20]) | size_t(p[21]) << 8;
        const std::string core(p.begin() + 22, p.begin() + 22 + std::min(cl, p.size() - 22));
        std::string why;
        if (magic != kMagic || ver != kVersion) why = "a different VeyAmux version";
        else if (core != h.core) why = "a different emulator (" + core + " / " + h.core + ")";
        else if (size != h.romSize || crc != h.romCrc) why = "a different game file";
        if (!why.empty()) {
            send(Reject, std::vector<uint8_t>(why.begin(), why.end()));
            if (h.say) h.say(tr::netRefused, why);
            drop();
            return;
        }
        helloOk_ = true;
        std::vector<uint8_t> q; put64(q, uint64_t(pingSent_ = nowNs()));
        send(Ping, q);
        return;
    }
    case Reject:
        if (isHost_) return;
        stop();
        if (h.say) h.say(tr::netSaidNo, std::string(p.begin(), p.end()));
        return;
    case Ping: send(Pong, p); return;
    case Pong: {
        if (!isHost_ || p.size() < 8 || state_ == Playing || pingSent_ == 0 || int64_t(get64(p.data())) != pingSent_) return;   // (the answer to our own ping)
        const int rtt = int((nowNs() - pingSent_) / 1000000);
        ping_ = rtt;
        // the controller has to travel one way within the delay; one frame extra for the wait on the frame clock
        const double frameMs = 1000.0 / std::max(1.0, h.fps);
        const int d = std::clamp(int(std::ceil(rtt / 2.0 / frameMs)) + 1, 1, 8);
        std::vector<uint8_t> s; put32(s, uint32_t(d)); put32(s, uint32_t(rtt));
        send(Start, s);
        begin(d);
        sendState(h);
        if (h.say) h.say(tr::netJoined, " · " + std::to_string(rtt) + " ms");
        return;
    }
    case Start:
        if (isHost_ || p.size() < 8) return;
        ping_ = int(get32(p.data() + 4));
        begin(int(std::clamp<uint32_t>(get32(p.data()), 1, 8)));
        if (h.say) h.say(tr::netYouJoined, " · " + std::to_string(ping_.load()) + " ms");
        return;
    case StateMsg:
        if (isHost_ || p.size() < 4) return;
        applyState(h, get32(p.data()), std::vector<uint8_t>(p.begin() + 4, p.end()));
        return;
    case Input: {
        if (p.size() < 16 || state_ != Playing) return;
        const uint32_t f = get32(p.data());
        if (f < frame_ || f - frame_ > kMaxAhead) return;   // (already run, or never sent by a VeyAmux)
        const int who = isHost_ ? 1 : 0;   // the other side's player
        auto& in = inputs_[f];
        in.buttons[who] = get32(p.data() + 4);
        for (int k = 0; k < 4; ++k) in.axes[who][k] = int16_t(uint16_t(p[8 + 2 * k] | p[9 + 2 * k] << 8));
        have_[f] |= uint8_t(1 << who);
        return;
    }
    case Crc: {
        if (isHost_ || p.size() < 8) return;
        hostCrc_[get32(p.data())] = get32(p.data() + 4);
        return;
    }
    case Resync:
        if (isHost_) sendStateNext_ = true;
        return;
    case Bye:
        stop();
        if (h.say) h.say(tr::netLeft, "");
        return;
    }
}

bool Netplay::pump(Hooks& h, int timeoutMs) {
    if (sock_ < 0) return false;
    pollfd pf{sock_, POLLIN, 0};
    if (::poll(&pf, 1, timeoutMs) <= 0) return true;
    uint8_t buf[65536];
    bool gone = false;   // (what came before the end is still read: a refusal's reason)
    const size_t most = !isHost_ ? kMaxMsg : helloOk_ ? kMaxToHost : kMaxHello;
    while (in_.size() < most + 5) {   // (the rest stays with the socket until this much has been handled)
        const ssize_t n = ::recv(sock_, buf, sizeof buf, 0);
        if (n > 0) { in_.insert(in_.end(), buf, buf + n); continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) break;
        gone = true;
        break;
    }
    size_t off = 0;
    while (in_.size() - off >= 5) {
        const uint32_t len = get32(in_.data() + off + 1);
        if (len > most) return false;
        if (in_.size() - off < 5 + size_t(len)) break;
        const Msg t = Msg(in_[off]);
        std::vector<uint8_t> p(in_.begin() + off + 5, in_.begin() + off + 5 + len);
        off += 5 + len;
        handle(h, t, p);
        if (sock_ < 0) return state_ != Off;   // (rejected / left / stopped while handling)
    }
    in_.erase(in_.begin(), in_.begin() + off);
    return !gone;
}

bool Netplay::step(Hooks& h, uint32_t localButtons, const int16_t localAxes[4], NetInput& out) {
    if (state_ == Off) return false;
    if (state_ == Waiting) {   // the host: a player knocking?
        if (sock_ < 0 && listen_ >= 0) {
            const int c = ::accept(listen_, nullptr, nullptr);
            if (c >= 0) { sock_ = c; nonBlocking(sock_); noDelay(sock_); connected_ = true; helloOk_ = false; in_.clear(); acceptedAt_ = nowNs(); }
        }
        if (sock_ >= 0 && !pump(h, 0) && state_ != Off) drop();
        // someone who connects and says nothing must not keep the real player out
        if (state_ == Waiting && sock_ >= 0 && nowNs() - acceptedAt_ > int64_t(kHelloMs) * 1000000) drop();
        if (state_ != Playing) return false;   // (just started: this frame is already the first one played together)
    }
    else if (state_ == Connecting) {   // the one joining: connected yet? Then hello and wait for the start
        if (!connected_) {
            pollfd pf{sock_, POLLOUT, 0};
            if (::poll(&pf, 1, 0) <= 0) return false;
            int err = 0; socklen_t el = sizeof err;
            getsockopt(sock_, SOL_SOCKET, SO_ERROR, &err, &el);
            if (err) { stop(); if (h.say) h.say(tr::netNoHost, ""); return false; }
            connected_ = true;
        }
        if (!helloSent_) {
            std::vector<uint8_t> p;
            put32(p, kMagic); put32(p, kVersion); put64(p, h.romSize); put32(p, h.romCrc);
            p.push_back(uint8_t(h.core.size())); p.push_back(uint8_t(h.core.size() >> 8));
            p.insert(p.end(), h.core.begin(), h.core.end());
            send(Hello, p);
            helloSent_ = true;
        }
        if (!pump(h, 0)) { if (state_ != Off) { stop(); if (h.say) h.say(tr::netClosed, ""); } return false; }
        if (state_ != Playing) return false;
    }
    // playing
    if (pendingState_ && pendingFrame_ <= frame_) { pendingState_ = false; applyState(h, pendingFrame_, std::move(pendingBytes_)); }
    if (sendStateNext_ && isHost_) { sendStateNext_ = false; sendState(h); }
    const int me = isHost_ ? 0 : 1;
    const uint32_t target = frame_ + uint32_t(delay_.load());
    if (!(have_[target] & (1 << me))) {
        auto& in = inputs_[target];
        in.buttons[me] = localButtons;
        for (int k = 0; k < 4; ++k) in.axes[me][k] = localAxes[k];
        have_[target] |= uint8_t(1 << me);
        std::vector<uint8_t> p;
        put32(p, target); put32(p, localButtons);
        for (int k = 0; k < 4; ++k) { p.push_back(uint8_t(uint16_t(localAxes[k]))); p.push_back(uint8_t(uint16_t(localAxes[k]) >> 8)); }
        if (!send(Input, p)) { stop(); if (h.say) h.say(tr::netClosed, ""); return false; }
    }
    // the other side's controller for this frame: wait for it (that keeps both in step)
    const int64_t until = nowNs() + int64_t(kStallMs) * 1000000;
    while (have_[frame_] != 3) {
        if (!pump(h, 5)) { if (state_ != Off) { stop(); if (h.say) h.say(tr::netClosed, ""); } return false; }
        if (state_ != Playing) return false;
        if ((h.abort && h.abort()) || nowNs() > until) {
            stop();
            if (h.say) h.say(tr::netSilent, "");
            return false;
        }
    }
    out = inputs_[frame_];
    inputs_.erase(frame_);
    have_.erase(frame_);
    ran_.emplace_back(frame_, out);
    while (ran_.size() > 600) ran_.pop_front();
    ++frame_;
    return true;
}

void Netplay::after(Hooks& h) {
    if (state_ != Playing || frame_ % kCrcEvery != 0 || !h.serialize) return;
    std::vector<uint8_t> st;
    if (!h.serialize(st)) return;
    const uint32_t c = crc32(st.data(), st.size());
    const uint32_t f = frame_;   // (the state before frame f runs)
    if (isHost_) {
        std::vector<uint8_t> p; put32(p, f); put32(p, c);
        send(Crc, p);
        return;
    }
    myCrc_[f] = c;
    // compare what both have (the host's checksum may come a little later)
    for (auto it = hostCrc_.begin(); it != hostCrc_.end();) {
        auto mine = myCrc_.find(it->first);
        if (mine == myCrc_.end()) { ++it; continue; }
        if (mine->second != it->second && !resyncAsked_) { resyncAsked_ = true; send(Resync, {}); }
        myCrc_.erase(mine);
        it = hostCrc_.erase(it);
    }
    while (myCrc_.size() > 20) myCrc_.erase(myCrc_.begin());
    while (hostCrc_.size() > 20) hostCrc_.erase(hostCrc_.begin());
}

} // namespace vey
