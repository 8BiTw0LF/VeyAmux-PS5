// The part of a made-up Sunshine that plays (tests/live/pc.py does the rest): host KEY KEY_ID PICTURES SOUND CHANNELS LOG [LOSE]
// The handshake on TCP 48010, pictures from UDP 47998, sound from 48000, and the encrypted control connection on 47999, as Sunshine does them
// (src/rtsp.cpp, src/stream.cpp). What the player's controller does is written to LOG. LOSE: of every so many pictures one never arrives whole.
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mbedtls/aes.h>
#include <mbedtls/gcm.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>
extern "C" {
#include <enet/enet.h>
}
using Bytes = std::vector<uint8_t>;
struct Unit { bool key; Bytes data; };
static std::vector<Unit> units(const char *file) { std::vector<Unit> u; std::ifstream f(file, std::ios::binary); for (uint32_t n; f.read(reinterpret_cast<char *>(&n), 4);) { Unit x; x.key = f.get(); x.data.resize(n); f.read(reinterpret_cast<char *>(x.data.data()), n); u.push_back(std::move(x)); } return u; }
static FILE *out; static std::atomic<bool> playing{ false }, over{ false }, wantKey{ false }; static std::atomic<size_t> packet{ 1392 };
static void put16(uint8_t *p, unsigned v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); } static void put32(uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v & 0xffff); } static void le32(uint8_t *p, uint32_t v) { std::memcpy(p, &v, 4); }
static int udp(int port) { const int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(uint16_t(port)); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(s, reinterpret_cast<sockaddr *>(&a), sizeof(a))) { std::perror("bind"); _exit(4); } return s; }
static sockaddr_in caller(int s, const char *ping) { sockaddr_in a{}; socklen_t n = sizeof(a); char b[64]; for (;;) { const ssize_t got = recvfrom(s, b, sizeof(b), 0, reinterpret_cast<sockaddr *>(&a), &n); if (got == 20 && !std::memcmp(b, ping, 16)) return a; } }

static void handshake(int channels) {
    const int s = socket(AF_INET, SOCK_STREAM, 0), on = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on)); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(48010); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (bind(s, reinterpret_cast<sockaddr *>(&a), sizeof(a)) || listen(s, 5)) { std::perror("rtsp"); _exit(4); }
    std::puts("ready"); std::fflush(stdout);
    while (!over) {
        const int c = accept(s, nullptr, nullptr); if (c < 0) continue;
        std::string q; char b[4096]; while (q.find("\r\n\r\n") == std::string::npos) { const ssize_t n = recv(c, b, sizeof(b), 0); if (n <= 0) break; q.append(b, size_t(n)); }
        if (const size_t l = q.find("Content-length: "); l != std::string::npos) { const size_t need = q.find("\r\n\r\n") + 4 + size_t(std::atoi(q.c_str() + l + 16)); while (q.size() < need) { const ssize_t n = recv(c, b, sizeof(b), 0); if (n <= 0) break; q.append(b, size_t(n)); } }
        const std::string what = q.substr(0, q.find(' ')), number = q.substr(q.find("CSeq: ") + 6, q.find("\r\n", q.find("CSeq: ")) - q.find("CSeq: ") - 6); std::string head = "RTSP/1.0 200 OK\r\nCSeq: " + number + "\r\n", body;
        if (what == "DESCRIBE") body = "a=x-ss-general.featureFlags:3\na=x-ss-general.encryptionSupported:5\na=x-ss-general.encryptionRequested:1\nsprop-parameter-sets=AAAAAU\na=fmtp:97 surround-params=21101\na=fmtp:97 surround-params=642012453\na=fmtp:97 surround-params=85301245673\n";
        if (what == "SETUP") head += std::string("Session: DEADBEEFCAFE;timeout = 90\r\nTransport: server_port=") + (q.find("=audio") != std::string::npos ? "48000\r\nX-SS-Ping-Payload: ABCDEFGHIJKLMNOP\r\n" : q.find("=video") != std::string::npos ? "47998\r\nX-SS-Ping-Payload: ABCDEFGHIJKLMNOP\r\n" : "47999\r\nX-SS-Connect-Data: 12345\r\n");
        if (what == "ANNOUNCE") { if (const size_t p = q.find("packetSize:"); p != std::string::npos) packet = size_t(std::atoi(q.c_str() + p + 11)); for (const char *k : { "clientViewportWd", "maxFPS", "x-nv-audio.surround.numChannels", "bitStreamFormat" }) if (const size_t p = q.find(k); p != std::string::npos) { std::fprintf(out, "%s\n", q.substr(p, q.find_first_of("\r\n", p) - p).c_str()); } std::fflush(out); if (q.find("surround.numChannels:" + std::to_string(channels)) == std::string::npos) std::fprintf(out, "WRONG channels\n"); }
        const std::string r = head + (body.empty() ? "" : "Content-length: " + std::to_string(body.size()) + "\r\n") + "\r\n" + body; (void)!write(c, r.data(), r.size()); shutdown(c, SHUT_WR); close(c); if (what == "PLAY") playing = true;
    }
}
static void control(const Bytes &key) {
    ENetAddress a{}; auto *in = reinterpret_cast<sockaddr_in *>(&a.address); in->sin_family = AF_INET; in->sin_port = htons(47999); in->sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.addressLength = sizeof(*in);
    enet_initialize(); ENetHost *h = enet_host_create(AF_INET, &a, 1, 0x30, 0, 0); if (!h) { std::puts("no control"); _exit(4); }
    mbedtls_gcm_context g; mbedtls_gcm_init(&g); mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key.data(), 128); uint32_t mine = 0; ENetPeer *who = nullptr; bool shaken = false;
    while (!over) {
        ENetEvent e; if (enet_host_service(h, &e, 20) <= 0) continue;
        if (e.type == ENET_EVENT_TYPE_CONNECT) { who = e.peer; std::fprintf(out, "connected %u\n", e.data); }
        else if (e.type == ENET_EVENT_TYPE_DISCONNECT) { std::fprintf(out, "left\n"); std::fflush(out); over = true; _exit(0); }
        else if (e.type == ENET_EVENT_TYPE_RECEIVE) {
            const uint8_t *p = e.packet->data; uint16_t kind, length; uint32_t seq; std::memcpy(&kind, p, 2); std::memcpy(&length, p + 2, 2); std::memcpy(&seq, p + 4, 4);
            if (kind != 1 || e.packet->dataLength < 28) { std::fprintf(out, "WRONG control %d\n", kind); enet_packet_destroy(e.packet); continue; }
            uint8_t iv[12] = {}; std::memcpy(iv, &seq, 4); iv[10] = iv[11] = 'C'; Bytes plain(size_t(length) - 20); if (mbedtls_gcm_auth_decrypt(&g, plain.size(), iv, 12, nullptr, 0, p + 8, 16, p + 24, plain.data())) { std::fprintf(out, "WRONG key\n"); enet_packet_destroy(e.packet); continue; }
            uint16_t type; std::memcpy(&type, plain.data(), 2); const uint8_t *d = plain.data() + 4;
            if (type == 0x0302 || type == 0x0305) { std::fprintf(out, "key picture\n"); wantKey = true; }
            else if (type == 0x0206) { uint32_t magic; std::memcpy(&magic, d + 4, 4); if (magic == 0x0c) { uint16_t n, buttons, high; int16_t lx, ly; std::memcpy(&n, d + 10, 2); std::memcpy(&buttons, d + 16, 2); std::memcpy(&lx, d + 20, 2); std::memcpy(&ly, d + 22, 2); std::memcpy(&high, d + 30, 2); std::fprintf(out, "pad %d %04x%04x %d %d %d %d\n", n, high, buttons, d[18], d[19], lx, ly); } else if (magic == 0x55000005) { uint32_t id; float x, y; std::memcpy(&id, d + 12, 4); std::memcpy(&x, d + 16, 4); std::memcpy(&y, d + 20, 4); std::fprintf(out, "touch %d %d %u %.2f %.2f\n", d[8], d[9], id, double(x), double(y)); } else if (magic == 0x55000006) { float v[3]; std::memcpy(v, d + 12, 12); static float told[3] = { 9, 9, 9 }; if (std::memcmp(told, v, 12)) std::memcpy(told, v, 12), std::fprintf(out, "motion %d %d %.2f %.2f %.2f\n", d[8], d[9], double(v[0]), double(v[1]), double(v[2])); } else std::fprintf(out, "input %08x\n", magic); }
            std::fflush(out); enet_packet_destroy(e.packet);
            if (!shaken && who) { shaken = true;       // the controller shakes, and its left trigger pushes back
                const auto tell = [&](uint16_t t, const Bytes &m) { Bytes q(4 + m.size()), c(8 + 16 + q.size()); std::memcpy(q.data(), &t, 2); const uint16_t n = uint16_t(m.size()), one = 1, all = uint16_t(4 + 16 + q.size()); std::memcpy(q.data() + 2, &n, 2); std::copy(m.begin(), m.end(), q.begin() + 4); std::memcpy(c.data(), &one, 2); std::memcpy(c.data() + 2, &all, 2); std::memcpy(c.data() + 4, &mine, 4); uint8_t v[12] = {}; std::memcpy(v, &mine, 4); v[10] = 'H'; v[11] = 'C'; ++mine; mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, q.size(), v, 12, nullptr, 0, q.data(), c.data() + 24, 16, c.data() + 8); enet_peer_send(who, 0, enet_packet_create(c.data(), c.size(), ENET_PACKET_FLAG_RELIABLE)); };
                tell(0x010b, { 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0x00, 0x80 }); Bytes t(4 + 2 * 10 + 2); t[2] = 0x08; t[3] = 0x21; t[5] = 0x07; t[7] = 0xff; tell(0x5503, t); tell(0x5501, { 0, 0, 100, 0, 2 }); }
        }
    }
}
int main(int, char **v) {
    Bytes key; for (const char *p = v[1]; *p; p += 2) { unsigned b; std::sscanf(p, "%2x", &b); key.push_back(uint8_t(b)); } out = std::fopen(v[6], "a"); const int channels = std::atoi(v[5]), lose = v[7] ? std::atoi(v[7]) : 0; const uint32_t keyId = uint32_t(std::atoi(v[2]));
    const auto pictures = units(v[3]), sound = units(v[4]); const int vs = udp(47998), as = udp(48000); std::thread([=] { handshake(channels); }).detach(); std::thread([=] { control(key); }).detach();
    std::thread([&] { const sockaddr_in to = caller(as, "ABCDEFGHIJKLMNOP"); while (!playing) usleep(500); auto next = std::chrono::steady_clock::now(); uint16_t seq = 0; for (size_t i = 0; !over; ++i, ++seq) { Bytes d = sound[i % sound.size()].data; { const uint8_t pad = uint8_t(16 - d.size() % 16); d.insert(d.end(), pad, pad); mbedtls_aes_context c; mbedtls_aes_init(&c); mbedtls_aes_setkey_enc(&c, key.data(), 128); uint8_t iv[16] = {}; put32(iv, keyId + seq); mbedtls_aes_crypt_cbc(&c, MBEDTLS_AES_ENCRYPT, d.size(), iv, d.data(), d.data()); mbedtls_aes_free(&c); } Bytes p(12 + d.size()); p[0] = 0x80; p[1] = 97; put16(&p[2], seq); put32(&p[4], uint32_t(i * 5)); std::copy(d.begin(), d.end(), p.begin() + 12); if (i % 97 != 96) sendto(as, p.data(), p.size(), 0, reinterpret_cast<const sockaddr *>(&to), sizeof(to)); next += std::chrono::milliseconds(5); std::this_thread::sleep_until(next); } }).detach();
    const sockaddr_in to = caller(vs, "ABCDEFGHIJKLMNOP"); while (!playing) usleep(500);
    const size_t kPacket = packet, kData = kPacket - 16; uint32_t frame = 1; uint16_t seq = 0; auto next = std::chrono::steady_clock::now();
    for (size_t i = 0; !over; ++i, ++frame) {
        if (i >= pictures.size()) i = 0;
        if (wantKey.exchange(false)) while (!pictures[i].key) i = (i + 1) % pictures.size();
        const Bytes &d = pictures[i].data; Bytes all(8 + d.size()); all[0] = 1; all[1] = 30; all[3] = pictures[i].key ? 2 : 1; const size_t last = (all.size() - 1) % kData + 1; all[4] = uint8_t(last); all[5] = uint8_t(last >> 8); std::copy(d.begin(), d.end(), all.begin() + 8); const size_t n = (all.size() + kData - 1) / kData; const bool drop = lose && frame % uint32_t(lose) == 0;
        // (up to four parts of a picture, each with its own count of packets)
        const size_t parts = std::min<size_t>(4, (n + 249) / 250), each = (n + parts - 1) / parts;
        for (size_t x = 0; x < n; ++x, ++seq) {
            const size_t part = x / each, first = part * each, count = std::min(each, n - first); Bytes p(16 + kPacket); p[0] = 0x90; put16(&p[2], seq); put32(&p[4], frame * 1500); le32(&p[16], uint32_t(seq) << 8); le32(&p[20], frame); p[24] = uint8_t(1 | (x == first ? 4 : 0) | (x == first + count - 1 ? 2 : 0)); p[26] = 0x10; p[27] = uint8_t(part << 4 | (parts - 1) << 6); le32(&p[28], uint32_t((x - first) << 12 | count << 22));
            const size_t from = x * kData, m = std::min(kData, all.size() - from); std::memcpy(&p[32], &all[from], m); if (!(drop && x == n / 2)) sendto(vs, p.data(), p.size(), 0, reinterpret_cast<const sockaddr *>(&to), sizeof(to));
            if (x % 32 == 31) usleep(500);             // (as Sunshine does: a large picture at once would not fit in the socket)
        }
        next += std::chrono::microseconds(16667); std::this_thread::sleep_until(next);
    }
}
