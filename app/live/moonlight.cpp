#include "moonlight.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstring>
#include <fstream>
#include <iterator>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include <mbedtls/bignum.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_crt.h>
extern "C" {
#include <Limelight.h>
}

#include "../../external/tinygltf/json.hpp"
#include "../../ps5/src/platform.h"
#include "../media/net.h"
#include "../retro.h"
#include "triggers.h"

namespace vey {

namespace moonlight {

// ---- keys

namespace {
struct Random {                                        // (one for each use: they are few)
    mbedtls_entropy_context e; mbedtls_ctr_drbg_context c; bool ok;
    Random() { mbedtls_entropy_init(&e); mbedtls_ctr_drbg_init(&c); ok = mbedtls_ctr_drbg_seed(&c, mbedtls_entropy_func, &e, nullptr, 0) == 0; }
    ~Random() { mbedtls_ctr_drbg_free(&c); mbedtls_entropy_free(&e); }
    std::string bytes(size_t n) { std::string s(n, '\0'); if (!ok || mbedtls_ctr_drbg_random(&c, reinterpret_cast<unsigned char *>(s.data()), n) != 0) { s.clear(); ok = false; } return s; }
};
const unsigned char *raw(const std::string &s) { return reinterpret_cast<const unsigned char *>(s.data()); }
std::string hex(const std::string &b) { static const char *const k = "0123456789abcdef"; std::string s; for (const char ch : b) { const auto c = uint8_t(ch); s += k[c >> 4]; s += k[c & 15]; } return s; }
std::string unhex(const std::string &h) {
    const auto v = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }; std::string out;
    for (size_t i = 0; i + 1 < h.size(); i += 2) { const int a = v(h[i]), b = v(h[i + 1]); if (a < 0 || b < 0) return {}; out += char(a * 16 + b); }
    return out;
}
std::string sha256(const std::string &d) { std::string o(32, '\0'); mbedtls_sha256(raw(d), d.size(), reinterpret_cast<unsigned char *>(o.data()), 0); return o; }
std::string sha1(const std::string &d) { std::string o(20, '\0'); mbedtls_sha1(raw(d), d.size(), reinterpret_cast<unsigned char *>(o.data())); return o; }
std::string aes(const std::string &in, const std::string &key, bool enc) {
    mbedtls_aes_context c; mbedtls_aes_init(&c); if (enc) mbedtls_aes_setkey_enc(&c, raw(key), 128); else mbedtls_aes_setkey_dec(&c, raw(key), 128);
    std::string out(in.size() / 16 * 16, '\0'); for (size_t i = 0; i + 16 <= in.size(); i += 16) mbedtls_aes_crypt_ecb(&c, enc ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT, raw(in) + i, reinterpret_cast<unsigned char *>(out.data()) + i);
    mbedtls_aes_free(&c); return out;
}
struct Certificate { mbedtls_x509_crt c; bool ok; explicit Certificate(const std::string &pem) { mbedtls_x509_crt_init(&c); ok = !pem.empty() && mbedtls_x509_crt_parse(&c, raw(pem), pem.size() + 1) == 0; } ~Certificate() { mbedtls_x509_crt_free(&c); } std::string signature() const { return ok ? std::string(reinterpret_cast<const char *>(c.sig.p), c.sig.len) : ""; } };
bool verify(const std::string &data, const std::string &signature, const std::string &pem) { Certificate x(pem); return x.ok && mbedtls_pk_verify(&x.c.pk, MBEDTLS_MD_SHA256, raw(sha256(data)), 32, raw(signature), signature.size()) == 0; }
std::string sign(const std::string &data, const std::string &pem) {
    Random r; mbedtls_pk_context k; mbedtls_pk_init(&k); std::string out(MBEDTLS_PK_SIGNATURE_MAX_SIZE, '\0'); size_t n = 0; const std::string h = sha256(data);
    const bool ok = r.ok && mbedtls_pk_parse_key(&k, raw(pem), pem.size() + 1, nullptr, 0, mbedtls_ctr_drbg_random, &r.c) == 0 && mbedtls_pk_sign(&k, MBEDTLS_MD_SHA256, raw(h), h.size(), reinterpret_cast<unsigned char *>(out.data()), out.size(), &n, mbedtls_ctr_drbg_random, &r.c) == 0;
    mbedtls_pk_free(&k); out.resize(ok ? n : 0); return out;
}
std::string pinOf(const std::string &pem) {            // how curl knows a server's key
    Certificate x(pem); if (!x.ok) return {};
    unsigned char der[1024], b64[64]; const int n = mbedtls_pk_write_pubkey_der(&x.c.pk, der, sizeof(der)); if (n <= 0) return {};
    const std::string h = sha256(std::string(reinterpret_cast<char *>(der) + sizeof(der) - n, size_t(n))); size_t w = 0; if (mbedtls_base64_encode(b64, sizeof(b64), &w, raw(h), h.size()) != 0) return {};
    return "sha256//" + std::string(reinterpret_cast<char *>(b64), w);
}

// ---- the PC's answers: tags one below the other
std::string tag(const std::string &xml, const std::string &name, size_t from = 0, size_t *end = nullptr) {
    const std::string open = "<" + name + ">", close = "</" + name + ">"; const size_t a = xml.find(open, from), b = a == std::string::npos ? a : xml.find(close, a); if (b == std::string::npos) return {};
    if (end) *end = b + close.size();
    std::string v = xml.substr(a + open.size(), b - a - open.size()); static const char *const names[][2] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&amp;", "&" } };
    for (const auto &n : names) for (size_t p = 0; (p = v.find(n[0], p)) != std::string::npos; ++p) v.replace(p, std::strlen(n[0]), n[1]);
    return v;
}
Error status(const std::string &xml) { const size_t p = xml.find("status_code=\""); if (p == std::string::npos) return Error::NotOne; const int c = std::atoi(xml.c_str() + p + 13); return c == 200 ? Error::None : c == 401 ? Error::Forgotten : Error::Refused; }

Error request(const Identity &me, const Host &h, bool https, const std::string &what, const std::string &more, int seconds, std::string &out, const std::atomic<bool> *stop) {
    Random r; net::Request q; const std::string name = h.address.find(':') != std::string::npos && h.address[0] != '[' ? "[" + h.address + "]" : h.address;
    q.url = std::string(https ? "https://" : "http://") + name + ":" + std::to_string(https ? h.https : h.http) + "/" + what + "?uniqueid=" + me.id + "&uuid=" + hex(r.bytes(16)) + (more.empty() ? "" : "&" + more); q.seconds = seconds; q.stop = stop;
    if (https) { q.only = pinOf(h.certificate); if (q.only.empty()) return Error::Changed; q.certificate = me.certificate; q.key = me.key; }        // (without it anyone could answer)
    net::Reply a = net::fetch(q); out = std::move(a.body);
    if (a.status == 0) return a.error.find("pinned") != std::string::npos ? Error::Changed : Error::Silent;
    return a.status == 401 ? Error::Forgotten : a.status == 200 ? Error::None : Error::NotOne;
}
void read(const std::string &xml, Host &h) {
    h.name = tag(xml, "hostname"); h.id = tag(xml, "uniqueid"); h.version = tag(xml, "appversion"); h.gfe = tag(xml, "GfeVersion"); h.codecs = std::atoi(tag(xml, "ServerCodecModeSupport").c_str()); h.running = std::atoi(tag(xml, "currentgame").c_str());
    if (const int p = std::atoi(tag(xml, "HttpsPort").c_str()); p > 0) h.https = p;
    if (const int p = std::atoi(tag(xml, "ExternalPort").c_str()); p > 0) h.http = p;
    if (const std::string m = tag(xml, "mac"); m.size() == 17 && m != "00:00:00:00:00:00") h.mac = m;
}
}  // namespace

Identity makeIdentity() {
    Identity out; Random r; if (!r.ok) return out;
    mbedtls_pk_context k; mbedtls_pk_init(&k); mbedtls_x509write_cert c; mbedtls_x509write_crt_init(&c); std::string cert(4096, '\0'), key(4096, '\0'); unsigned char serial[1] = { 1 };
    const time_t now = time(nullptr); std::tm a{}; gmtime_r(&now, &a); char from[40], to[40]; std::snprintf(from, sizeof(from), "%04d%02d%02d000000", (a.tm_year + 1900) % 10000, (a.tm_mon + 1) % 100, a.tm_mday % 100); std::snprintf(to, sizeof(to), "%04d0101000000", (a.tm_year + 1920) % 10000);
    const bool ok = mbedtls_pk_setup(&k, mbedtls_pk_info_from_type(MBEDTLS_PK_RSA)) == 0 && mbedtls_rsa_gen_key(mbedtls_pk_rsa(k), mbedtls_ctr_drbg_random, &r.c, 2048, 65537) == 0
        && (mbedtls_x509write_crt_set_version(&c, MBEDTLS_X509_CRT_VERSION_3), mbedtls_x509write_crt_set_md_alg(&c, MBEDTLS_MD_SHA256), mbedtls_x509write_crt_set_subject_key(&c, &k), mbedtls_x509write_crt_set_issuer_key(&c, &k), true)
        && mbedtls_x509write_crt_set_serial_raw(&c, serial, 1) == 0 && mbedtls_x509write_crt_set_subject_name(&c, "CN=NVIDIA GameStream Client") == 0 && mbedtls_x509write_crt_set_issuer_name(&c, "CN=NVIDIA GameStream Client") == 0 && mbedtls_x509write_crt_set_validity(&c, from, to) == 0
        && mbedtls_x509write_crt_pem(&c, reinterpret_cast<unsigned char *>(cert.data()), cert.size(), mbedtls_ctr_drbg_random, &r.c) == 0 && mbedtls_pk_write_key_pem(&k, reinterpret_cast<unsigned char *>(key.data()), key.size()) == 0;
    if (ok) { out.certificate = cert.c_str(); out.key = key.c_str(); out.id = hex(r.bytes(8)); }
    mbedtls_x509write_crt_free(&c); mbedtls_pk_free(&k); return out;
}

Error ask(const Identity &me, const std::string &address, Host &host, const std::atomic<bool> *stop) {
    Host h = host; h.address = address; std::string xml; bool known = false;
    // over HTTPS first: there it says whether it still knows this console
    if (h.paired && !h.certificate.empty()) known = request(me, h, true, "serverinfo", "", 5, xml, stop) == Error::None && status(xml) == Error::None;
    if (!known) { if (const Error e = request(me, h, false, "serverinfo", "", 5, xml, stop); e != Error::None) return e; }
    if (const Error e = status(xml); e != Error::None) return e;
    read(xml, h); h.paired = known && tag(xml, "PairStatus") == "1"; if (h.id.empty()) return Error::NotOne;
    host = h; return Error::None;
}

Error pair(const Identity &me, Host &host, const std::string &pin, const std::atomic<bool> *stop) {
    Host h = host; h.certificate.clear(); const bool fresh = std::atoi(h.version.c_str()) >= 7; const auto hash = [fresh](const std::string &d) { return fresh ? sha256(d) : sha1(d); }; const size_t length = fresh ? 32 : 20;
    Random r; const std::string salt = r.bytes(16), challenge = r.bytes(16), secret = r.bytes(16); if (!r.ok) return Error::Refused;
    std::string xml, key = hash(salt + pin); key.resize(16); static const char *const common = "devicename=VeyAmux&updateState=1&";
    const auto no = [&](Error e) { std::string x; request(me, h, false, "unpair", "", 5, x, nullptr); return e; };
    const auto step = [&](const std::string &more, int seconds, bool https = false) { Error e = request(me, h, https, "pair", common + more, seconds, xml, stop); if (e == Error::None) e = status(xml); return e != Error::None ? e : tag(xml, "paired") == "1" ? Error::None : Error::Refused; };
    // our certificate for its: this one waits until the digits are typed there
    if (const Error e = step("phrase=getservercert&salt=" + hex(salt) + "&clientcert=" + hex(me.certificate), 180); e != Error::None) return e;
    const std::string cert = unhex(tag(xml, "plaincert")); if (cert.empty()) return no(Error::Busy);
    // both show that they know the digits, and the PC that the certificate is its own
    if (const Error e = step("clientchallenge=" + hex(aes(challenge, key, true)), 8); e != Error::None) return no(e);
    const std::string answer = aes(unhex(tag(xml, "challengeresponse")), key, false); if (answer.size() < length + 16) return no(Error::Refused);
    std::string mine = hash(answer.substr(length, 16) + Certificate(me.certificate).signature() + secret); mine.resize(32);
    if (const Error e = step("serverchallengeresp=" + hex(aes(mine, key, true)), 8); e != Error::None) return no(e);
    const std::string its = unhex(tag(xml, "pairingsecret")); if (its.size() <= 16) return no(Error::Refused);
    if (!verify(its.substr(0, 16), its.substr(16), cert)) return no(Error::Changed);
    if (hash(challenge + Certificate(cert).signature() + its.substr(0, 16)) != answer.substr(0, length)) return no(Error::WrongPin);
    if (const Error e = step("clientpairingsecret=" + hex(secret + sign(secret, me.key)), 8); e != Error::None) return no(e);
    h.certificate = cert; if (const Error e = step("phrase=pairchallenge", 8, true); e != Error::None) return no(e);
    h.paired = true; host = h; return Error::None;
}

Error games(const Identity &me, const Host &host, std::vector<Game> &out, const std::atomic<bool> *stop) {
    std::string xml; if (const Error e = request(me, host, true, "applist", "", 10, xml, stop); e != Error::None) return e;
    if (const Error e = status(xml); e != Error::None) return e;
    out.clear(); for (size_t at = 0, end = 0;; at = end) { const std::string app = tag(xml, "App", at, &end); if (app.empty()) return Error::None; if (const Game g{ std::atoi(tag(app, "ID").c_str()), tag(app, "AppTitle") }; g.id) out.push_back(g); }
}
Error picture(const Identity &me, const Host &host, int game, std::string &png, const std::atomic<bool> *stop) { const Error e = request(me, host, true, "appasset", "appid=" + std::to_string(game) + "&AssetType=2&AssetIdx=0", 15, png, stop); return e != Error::None ? e : png.size() > 100 && status(png) != Error::Refused ? Error::None : Error::Refused; }
Error quit(const Identity &me, const Host &host, const std::atomic<bool> *stop) { std::string xml; Error e = request(me, host, true, "cancel", "", 30, xml, stop); if (e == Error::None) e = status(xml); return e != Error::None ? e : tag(xml, "cancel") == "0" ? Error::Refused : Error::None; }

bool wake(const Host &host) {
    unsigned m[6]; if (std::sscanf(host.mac.c_str(), "%x:%x:%x:%x:%x:%x", &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 6) return false;
    uint8_t packet[102]; std::memset(packet, 0xff, 6); for (int i = 0; i < 16; ++i) for (int j = 0; j < 6; ++j) packet[6 + i * 6 + j] = uint8_t(m[j]);
    const int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1; if (s < 0) return false;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on)); int sent = 0; sockaddr_in to{}, own{}; to.sin_family = AF_INET; to.sin_addr.s_addr = INADDR_BROADCAST; const bool there = net::address(host.address, 9, own);
    for (const int port : { 9, 7, 47998, 47999, 48000, 48002, 48010 }) { to.sin_port = htons(uint16_t(port)); sent += sendto(s, packet, sizeof(packet), 0, reinterpret_cast<sockaddr *>(&to), sizeof(to)) > 0; if (there) { own.sin_port = to.sin_port; sent += sendto(s, packet, sizeof(packet), 0, reinterpret_cast<sockaddr *>(&own), sizeof(own)) > 0; } }
    ::close(s); return sent > 0;
}

// Sunshine says where it is by mDNS: whoever answers the question for _nvstream._tcp.local is one
std::vector<std::string> find(double seconds, const std::atomic<bool> *stop) {
    std::vector<std::string> out; const int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return out;
    static const unsigned char question[] = "\0\0\0\0\0\1\0\0\0\0\0\0\x09_nvstream\x04_tcp\x05local\0\0\x0c\x80\x01";      // (the last: answer to me alone)
    const timeval wait = { 0, 200000 }; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait)); sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(5353); inet_pton(AF_INET, "224.0.0.251", &to.sin_addr);
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_SUNSHINE")) { inet_pton(AF_INET, t, &to.sin_addr); to.sin_port = htons(15353); }
#endif
    const auto from = std::chrono::steady_clock::now(); int sent = 0;
    for (double t = 0; t < seconds && !(stop && *stop); t = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count()) {
        if (sent < 3 && t >= seconds * sent / 4) { if (sendto(s, question, sizeof(question) - 1, 0, reinterpret_cast<sockaddr *>(&to), sizeof(to)) < 0 && !sent) logLine("moonlight: no search for PCs (errno %d)", errno); ++sent; }
        char answer[2048], text[INET_ADDRSTRLEN] = ""; sockaddr_in who{}; socklen_t n = sizeof(who); const ssize_t got = recvfrom(s, answer, sizeof(answer), 0, reinterpret_cast<sockaddr *>(&who), &n); if (got < 20 || !(uint8_t(answer[2]) & 0x80)) continue;
        if (std::string(answer, size_t(got)).find("\x09_nvstream") == std::string::npos || !inet_ntop(AF_INET, &who.sin_addr, text, sizeof(text))) continue;
        if (std::find(out.begin(), out.end(), text) == out.end()) out.push_back(text);
    }
    ::close(s); return out;
}

}  // namespace moonlight

// ---- the page's PCs

using namespace moonlight;
namespace {
const Text *textOf(Error e) {
    switch (e) { case Error::Silent: case Error::Network: return &tr::moonSilent; case Error::NotOne: return &tr::moonNotOne; case Error::Forgotten: return &tr::moonForgotten; case Error::Changed: return &tr::moonChanged; case Error::WrongPin: return &tr::moonWrongPin; case Error::Busy: return &tr::moonBusy; case Error::OtherGame: return &tr::moonOther; default: return &tr::moonRefused; }
}
}

Moonlight::~Moonlight() { leave(); quit_ = stop_ = true; cv_.notify_all(); for (std::thread &t : threads_) if (t.joinable()) t.join(); }
void Moonlight::push(int which, std::function<void()> job) { { std::lock_guard l(m_); if (!threads_[which].joinable()) threads_[which] = std::thread([this, which] { work(which); }); jobs_[which].push_back(std::move(job)); if (!which) ++busy_; } cv_.notify_all(); }
void Moonlight::work(int which) {
    for (;;) { std::function<void()> job; { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || !jobs_[which].empty(); }); if (quit_) return; job = std::move(jobs_[which].front()); jobs_[which].pop_front(); } job(); if (!which) { std::lock_guard l(m_); --busy_; ++number_; } }
}
Moonlight::Pc *Moonlight::pc(const std::string &id) { for (Pc &p : pcs_) if (p.host.id == id) return &p; return nullptr; }
void Moonlight::say(const Text *t) { std::lock_guard l(m_); message_ = t; ++number_; }

void Moonlight::load() {
    std::ifstream f(folder_ + "/pcs.json"); const auto j = nlohmann::json::parse(f, nullptr, false); if (!j.is_object()) return;
    const auto text = [](const nlohmann::json &o, const char *k) { const auto i = o.find(k); return i != o.end() && i->is_string() ? i->get<std::string>() : std::string(); }; const auto number = [](const nlohmann::json &o, const char *k, int d) { const auto i = o.find(k); return i != o.end() && i->is_number_integer() ? i->get<int>() : d; };
    me_ = { text(j, "certificate"), text(j, "key"), text(j, "id") }; if (const auto a = j.find("pcs"); a != j.end() && a->is_array()) for (const auto &o : *a) if (o.is_object()) {
        Pc p; Host &h = p.host; h.id = text(o, "id"); h.name = text(o, "name"); h.address = text(o, "address"); h.version = text(o, "version"); h.gfe = text(o, "gfe"); h.certificate = text(o, "certificate"); h.mac = text(o, "mac"); h.http = number(o, "http", 47989); h.https = number(o, "https", 47984); h.codecs = number(o, "codecs", 0); h.paired = !h.certificate.empty(); if (!h.id.empty() && !h.address.empty()) pcs_.push_back(p); }
}
void Moonlight::save() {                               // (m_ held)
    nlohmann::json j; j["certificate"] = me_.certificate; j["key"] = me_.key; j["id"] = me_.id; j["pcs"] = nlohmann::json::array();
    for (const Pc &p : pcs_) { const Host &h = p.host; j["pcs"].push_back({ { "id", h.id }, { "name", h.name }, { "address", h.address }, { "version", h.version }, { "gfe", h.gfe }, { "certificate", h.certificate }, { "mac", h.mac }, { "http", h.http }, { "https", h.https }, { "codecs", h.codecs } }); }
    const std::string file = folder_ + "/pcs.json", part = file + ".new"; unlink(part.c_str()); const int fd = ::open(part.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600); if (fd < 0) { logLine("moonlight: the PCs could not be kept"); return; }
    ::close(fd); { std::ofstream f(part); f << j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace); if (!f.flush()) return; } std::rename(part.c_str(), file.c_str());
}
void Moonlight::make() { if (me_.valid()) return; const Identity i = makeIdentity(); std::lock_guard l(m_); me_ = i; if (i.valid()) save(); else logLine("moonlight: no key could be made"); }

void Moonlight::open(const std::string &folder) {
    { std::lock_guard l(m_); stop_ = false; open_.clear(); message_ = nullptr; if (folder_ != folder) { folder_ = folder; for (const std::string &d : { folder.substr(0, folder.rfind('/')), folder, folder + "/pictures" }) mkdir(d.c_str(), 0777); load(); } }
    refresh();
}
void Moonlight::refresh() {
    std::string id; int n; { std::lock_guard l(m_); id = open_; n = ++number_; message_ = nullptr; if (busy_ > 1) return; }
    if (id.empty()) push(0, [this] { make(); look(true); }); else push(0, [this, id, n] { list(id, n); });
}
void Moonlight::look(bool search) {                    // how the PCs are, and which others there are
    std::vector<Pc> all; { std::lock_guard l(m_); all = pcs_; }
    std::vector<std::thread> each; for (Pc &p : all) each.emplace_back([this, &p] { Host h = p.host; p.online = ask(me_, h.address, h, &stop_) == Error::None && h.id == p.host.id; if (p.online) { if (!h.paired) h.certificate.clear(); if (h.mac.empty()) h.mac = p.host.mac; p.host = h; } p.asked = true; });
    for (std::thread &t : each) t.join();
    { std::lock_guard l(m_); for (const Pc &p : all) if (Pc *q = pc(p.host.id)) { q->host = p.host; q->online = p.online; q->asked = true; } save(); ++number_; }
    if (!search) return;
    std::vector<std::string> others; for (const std::string &a : find(2, &stop_)) {
        Host h; if (ask(me_, a, h, &stop_) != Error::None) continue;
        std::lock_guard l(m_); if (Pc *q = pc(h.id)) { if (q->host.address != a && !q->online) { q->host.address = a; q->online = true; save(); } } else others.push_back(h.name + "\n" + a);      // (a PC gets a new address now and then)
    }
    std::lock_guard l(m_); found_ = others; ++number_;
}
void Moonlight::add(const std::string &address) {
    std::string a = address; while (!a.empty() && a.back() == ' ') a.pop_back(); a.erase(0, std::min(a.find_first_not_of(' '), a.size())); if (a.empty()) return;
    push(0, [this, a] {
        make(); say(nullptr); Host h; if (const size_t c = a.find(':'); c != std::string::npos && a.find(':', c + 1) == std::string::npos) h.http = std::atoi(a.c_str() + c + 1);
        const Error e = ask(me_, a.substr(0, a.find(':') != std::string::npos && a.find(':') == a.rfind(':') ? a.find(':') : std::string::npos), h, &stop_); if (e != Error::None) { say(textOf(e)); return; }
        { std::lock_guard l(m_); if (Pc *q = pc(h.id)) { q->host.address = h.address; q->online = true; } else pcs_.push_back({ h, true, true, {} }); found_.erase(std::remove_if(found_.begin(), found_.end(), [&](const std::string &f) { return f.substr(f.find('\n') + 1) == h.address; }), found_.end()); save(); open_ = h.id; ++number_; }
        list(h.id, 0);
    });
}
void Moonlight::list(const std::string &id, int) {     // the games of a PC, which is woken and paired on the way
    Host h; { std::lock_guard l(m_); const Pc *p = pc(id); if (!p) return; h = p->host; message_ = nullptr; }
    const auto gone = [&] { std::lock_guard l(m_); return stop_ || open_ != id; }; const auto fail = [&](const Text *t) { std::lock_guard l(m_); if (open_ == id) { message_ = t; ++number_; } };
    const std::string kept = h.certificate; Error e = ask(me_, h.address, h, &stop_);
    if (e != Error::None && !h.mac.empty() && wake(h)) {
        fail(&tr::moonWaking); for (int i = 0; i < 40 && e != Error::None && !gone(); ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1500)); if (i % 6 == 5) wake(h); e = ask(me_, h.address, h, &stop_); }
        if (e == Error::None) { fail(nullptr); std::this_thread::sleep_for(std::chrono::seconds(2)); }     // (Sunshine has only just started)
    }
    if (gone()) return;
    if (e != Error::None) { fail(textOf(e)); std::lock_guard l(m_); if (Pc *p = pc(id)) p->online = false; return; }
    if (!h.paired) {
        Random r; std::string pin; for (const char c : r.bytes(4)) pin += char('0' + uint8_t(c) % 10);
#if defined(PS5_HOST_REFERENCE)
        if (const char *t = std::getenv("VEYAMUX_PIN")) pin = t;
#endif
        if (pin.size() != 4) { fail(&tr::moonRefused); return; }
        { std::lock_guard l(m_); pin_ = pin; ++number_; } e = pair(me_, h, pin, &stop_); { std::lock_guard l(m_); pin_.clear(); ++number_; }
        if (e != Error::None) { if (!gone()) fail(textOf(e)); return; }
        logLine("moonlight: paired");
    }
    if (h.certificate.empty()) h.certificate = kept;
    std::vector<Game> g; e = games(me_, h, g, &stop_); std::lock_guard l(m_); if (Pc *p = pc(id)) { if (h.mac.empty()) h.mac = p->host.mac; p->host = h; p->online = true; if (e == Error::None) p->games = g; save(); }
    if (open_ == id) { message_ = e != Error::None ? textOf(e) : g.empty() ? &tr::moonNoGames : nullptr; ++number_; }
}

Moonlight::View Moonlight::view() {
    std::lock_guard l(m_); View v; v.busy = busy_ > 0; v.message = message_; v.number = number_; v.pin = pin_;
    if (const Pc *p = open_.empty() ? nullptr : pc(open_)) {
        v.inPc = true; v.pc = p->host.name; for (const Game &g : p->games) { Item i; i.kind = Item::Game; i.name = g.name; i.game = g.id; i.running = g.id == p->host.running; if (i.running) v.running = g.name; i.key = p->host.id + "-" + std::to_string(g.id); if (const auto f = pictures_.find(i.key); f != pictures_.end()) i.pictureFile = f->second; v.items.push_back(i); }
        return v;
    }
    for (const Pc &p : pcs_) { Item i; i.name = p.host.name.empty() ? p.host.address : p.host.name; i.key = p.host.id; i.online = p.online; i.paired = p.host.paired; i.canWake = !p.host.mac.empty(); v.items.push_back(i); }
    for (const std::string &f : found_) { Item i; i.kind = Item::Found; const size_t n = f.find('\n'); i.name = f.substr(0, n); i.key = f.substr(n + 1); i.online = true; v.items.push_back(i); }
    Item last; last.kind = Item::Add; v.items.push_back(last); return v;
}
void Moonlight::enter(int item) {
    const View v = view(); if (v.inPc || item < 0 || item >= int(v.items.size())) return;
    const Item &i = v.items[size_t(item)]; if (i.kind == Item::Found) { add(i.key); return; }
    if (i.kind != Item::Pc) return;
    { std::lock_guard l(m_); open_ = i.key; stop_ = false; message_ = nullptr; ++number_; } push(0, [this, id = i.key] { list(id, 0); });
}
bool Moonlight::back() {
    std::lock_guard l(m_); const bool in = !open_.empty(); stop_ = threads_[0].joinable(); jobs_[1].clear(); busy_ -= int(jobs_[0].size()); jobs_[0].clear(); open_.clear(); message_ = nullptr; ++number_;
    if (!threads_[0].joinable()) return in;
    jobs_[0].push_back([this] { stop_ = false; }); ++busy_; cv_.notify_all(); return in;                              // (what is on its way is broken off first)
}
void Moonlight::forget(int item) { const View v = view(); if (v.inPc || item < 0 || item >= int(v.items.size()) || v.items[size_t(item)].kind != Item::Pc) return; std::lock_guard l(m_); pcs_.erase(std::remove_if(pcs_.begin(), pcs_.end(), [&](const Pc &p) { return p.host.id == v.items[size_t(item)].key; }), pcs_.end()); save(); ++number_; }
void Moonlight::quitGame() {
    std::string id; { std::lock_guard l(m_); id = open_; } if (id.empty()) return;
    push(0, [this, id] { Host h; { std::lock_guard l(m_); const Pc *p = pc(id); if (!p) return; h = p->host; } const Error e = quit(me_, h, &stop_); if (e != Error::None) say(e == Error::Refused ? &tr::moonNotOurs : textOf(e)); else list(id, 0); });
}
void Moonlight::want(int item) {
    const View v = view(); if (!v.inPc || item < 0 || item >= int(v.items.size())) return;
    const Item i = v.items[size_t(item)]; Host h; std::string file; { std::lock_guard l(m_); const Pc *p = pc(open_); if (!p || !p->online || !asked_.insert(i.key).second) return; h = p->host; std::string safe; for (const char c : i.key) safe += std::isalnum(uint8_t(c)) || c == '-' ? c : '_'; file = folder_ + "/pictures/moonlight-" + safe + ".png"; }
    push(1, [this, h, i, file] {
        if (access(file.c_str(), F_OK) != 0) { std::string png; if (picture(me_, h, i.game, png, &quit_) != Error::None || png.size() < 100) return; std::ofstream(file, std::ios::binary).write(png.data(), std::streamsize(png.size())); }
        std::lock_guard l(m_); pictures_[i.key] = file; ++number_;
    });
}

// ---- playing (one at a time: moonlight-common-c knows only one)

namespace {
Moonlight *now = nullptr; Live *sink = nullptr; std::atomic<bool> reached{ false }; int format = 0; std::vector<uint8_t> whole; int lastPicture = 0; std::atomic<uint32_t> feels{ 0 }; /* which pads the PC wants to know the motion of, two bits each */ std::atomic<int> lines{ 0 };

int setup(int f, int width, int height, int, void *, int) { format = f; lastPicture = 0; return sink->pictures(f & VIDEO_FORMAT_MASK_H265 ? Live::Codec::Hevc : f & VIDEO_FORMAT_MASK_AV1 ? Live::Codec::Av1 : Live::Codec::H264, width, height, f & VIDEO_FORMAT_MASK_10BIT) ? 0 : -1; }
int submit(PDECODE_UNIT d) {
    whole.clear(); for (PLENTRY e = d->bufferList; e; e = e->next) whole.insert(whole.end(), reinterpret_cast<uint8_t *>(e->data), reinterpret_cast<uint8_t *>(e->data) + e->length);
    if (lastPicture && d->frameNumber > lastPicture + 1) sink->missed(d->frameNumber - lastPicture - 1);
    lastPicture = d->frameNumber; return sink->picture(whole.data(), whole.size(), d->frameType == FRAME_TYPE_IDR) ? DR_OK : DR_NEED_IDR;
}
int soundSetup(int, const POPUS_MULTISTREAM_CONFIGURATION c, void *, int) { return sink->sound(c->channelCount, c->streams, c->coupledStreams, c->mapping) ? 0 : -1; }
void soundPacket(char *data, int size) { sink->heard(reinterpret_cast<const uint8_t *>(data), size); }
void failed(int stage, int code) { logLine("moonlight: %s failed: %d", LiGetStageName(stage), code); }
void begun() { reached = true; logLine("moonlight: connected"); }
void over(int code) { reached = false; logLine("moonlight: over: %d", code); sink->end(code == ML_ERROR_GRACEFUL_TERMINATION ? nullptr : code == ML_ERROR_NO_VIDEO_TRAFFIC || code == ML_ERROR_NO_VIDEO_FRAME ? &tr::moonNoPicture : code == ML_ERROR_PROTECTED_CONTENT ? &tr::moonProtected : &tr::liveLost); }
void line(const char *f, ...) { if (++lines > 300) return; char t[512];         // (a bad network says the same over and over)
    va_list a; va_start(a, f); std::vsnprintf(t, sizeof(t), f, a); va_end(a); for (size_t n = std::strlen(t); n && t[n - 1] == '\n';) t[--n] = 0; if (t[0]) logLine("moonlight: %s", t); }
void bright(bool on) { logLine("moonlight: the PC sends %s", on ? "HDR" : "ordinary colour"); sink->hdr(on); }
void shake(unsigned short pad, unsigned short low, unsigned short high) { if (now->rumble) now->rumble(pad, float(low) / 65535, float(high) / 65535); }
void feeling(uint16_t pad, uint8_t kind, uint16_t rate) { if (pad > 3 || (kind != LI_MOTION_TYPE_ACCEL && kind != LI_MOTION_TYPE_GYRO)) return; const uint32_t bit = 1u << (pad * 2 + kind - 1); if (rate) feels |= bit; else feels &= ~bit; }
void resist(uint16_t pad, uint8_t flags, uint8_t left, uint8_t right, uint8_t *l, uint8_t *r) { uint8_t c[dualsense::kSize]; if (now->triggers && dualsense::commands(flags & DS_EFFECT_LEFT_TRIGGER ? &left : nullptr, l, flags & DS_EFFECT_RIGHT_TRIGGER ? &right : nullptr, r, c)) now->triggers(pad, c); }
}  // namespace

bool Moonlight::begin(const std::string &id, int game, const Choice &c, bool surround) {
    Host h; { std::lock_guard l(m_); const Pc *p = pc(id); if (!live || !p || !p->host.paired) return false; h = p->host; } leave(); live->open(); now = this; sink = live; reached = false; lines = 0; for (LivePad &p : last_) p = {}; arrived_ = 0;
    starting_ = true; starter_ = std::thread([this, h, c, surround, game] { start(h, game, c, surround); starting_ = false; }); return true;
}
bool Moonlight::play(int item, const Choice &c, bool surround) {
    const View v = view(); if (!v.inPc || item < 0 || item >= int(v.items.size())) return false;
    return begin(openPc(), v.items[size_t(item)].game, c, surround);
}
bool Moonlight::again(const std::string &id, int game, const Choice &c, bool surround) {
    { std::lock_guard l(m_); if (!pc(id)) return false; open_ = id; stop_ = false; message_ = nullptr; ++number_; } return begin(id, game, c, surround);
}
std::string Moonlight::openPc() { std::lock_guard l(m_); return open_; }
void Moonlight::start(Host h, int game, Choice c, bool surround) {
    std::string xml; const auto no = [&](Error e) { live->end(textOf(e)); };
    Error there = request(me_, h, true, "serverinfo", "", 5, xml, &stop_);
    if (there != Error::None && !stop_ && wake(h)) for (int i = 0; i < 40 && there != Error::None && !stop_; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1500)); if (i % 6 == 5) wake(h); there = request(me_, h, true, "serverinfo", "", 5, xml, &stop_); }      // (it slept)
    if (there == Error::None && status(xml) == Error::None) read(xml, h);
    if (h.running && h.running != game) { no(Error::OtherGame); return; }
    Random r; const std::string key = r.bytes(16), iv = r.bytes(4) + std::string(12, '\0'); if (!r.ok) { no(Error::Refused); return; }
    uint32_t keyId = 0; for (int i = 0; i < 4; ++i) keyId = keyId << 8 | uint8_t(iv[size_t(i)]);
    const int width = c.height == 720 ? 1280 : c.height == 1440 ? 2560 : c.height == 2160 ? 3840 : 1920, audio = surround ? AUDIO_CONFIGURATION_71_SURROUND : AUDIO_CONFIGURATION_STEREO;
    int formats = VIDEO_FORMAT_H264; if (h.codecs & SCM_HEVC) formats |= VIDEO_FORMAT_H265; const bool hdr = c.hdr && (h.codecs & SCM_HEVC_MAIN10); if (hdr) formats |= VIDEO_FORMAT_H265_MAIN10;         // (AV1 is not for the console's chip)
    const std::string more = "appid=" + std::to_string(game) + "&mode=" + std::to_string(width) + "x" + std::to_string(c.height) + "x" + std::to_string(c.fps) + "&additionalStates=1&sops=0&rikey=" + hex(key) + "&rikeyid=" + std::to_string(int32_t(keyId)) + "&localAudioPlayMode=0&surroundAudioInfo=" + std::to_string(SURROUNDAUDIOINFO_FROM_AUDIO_CONFIGURATION(audio)) + "&remoteControllersBitmap=1&gcmap=1&gcpersist=0" + (hdr ? "&hdrMode=1&clientHdrCapVersion=0&clientHdrCapSupportedFlagsInUint32=0&clientHdrCapMetaDataId=NV_STATIC_METADATA_TYPE_1&clientHdrCapDisplayData=0x0x0x0x0x0x0x0x0x0x0" : "") + LiGetLaunchUrlQueryParameters();
    Error e = request(me_, h, true, h.running == game ? "resume" : "launch", more, 60, xml, &stop_); if (e == Error::None) e = status(xml); if (e != Error::None) { no(e); return; }
    { std::lock_guard l(m_); if (Pc *p = pc(h.id)) p->host.running = game; }
    sockaddr_in a{}; char address[INET_ADDRSTRLEN] = ""; if (!net::address(h.address, 0, a) || !inet_ntop(AF_INET, &a.sin_addr, address, sizeof(address))) { no(Error::Silent); return; }
    STREAM_CONFIGURATION s; LiInitializeStreamConfiguration(&s); s.width = width; s.height = c.height; s.fps = c.fps; s.packetSize = 1392; s.streamingRemotely = STREAM_CFG_AUTO; s.audioConfiguration = audio; s.supportedVideoFormats = formats; s.clientRefreshRateX100 = c.fps * 100; s.colorSpace = COLORSPACE_REC_709; s.colorRange = COLOR_RANGE_LIMITED; s.encryptionFlags = ENCFLG_ALL;
    s.bitrate = c.mbit ? c.mbit * 1000 : int(std::clamp(20000 * std::pow(double(width) * c.height * c.fps / (1920. * 1080 * 60), .8), 5000., 150000.)); std::memcpy(s.remoteInputAesKey, key.data(), 16); std::memcpy(s.remoteInputAesIv, iv.data(), 16);
    const std::string session = tag(xml, "sessionUrl0"); SERVER_INFORMATION i; LiInitializeServerInformation(&i); i.address = address; i.serverInfoAppVersion = h.version.c_str(); i.serverInfoGfeVersion = h.gfe.empty() ? nullptr : h.gfe.c_str(); i.rtspSessionUrl = session.empty() ? nullptr : session.c_str(); i.serverCodecModeSupport = h.codecs;
    DECODER_RENDERER_CALLBACKS d; LiInitializeVideoCallbacks(&d); d.setup = setup; d.submitDecodeUnit = submit; d.capabilities = CAPABILITY_DIRECT_SUBMIT;                 // (it is only put in line there)
    AUDIO_RENDERER_CALLBACKS o; LiInitializeAudioCallbacks(&o); o.init = soundSetup; o.decodeAndPlaySample = soundPacket; o.capabilities = CAPABILITY_DIRECT_SUBMIT;
    CONNECTION_LISTENER_CALLBACKS l; LiInitializeConnectionCallbacks(&l); l.stageFailed = failed; l.connectionStarted = begun; l.connectionTerminated = over; l.rumble = shake; l.setHdrMode = bright; live->hdr(false); l.setAdaptiveTriggers = resist; l.setMotionEventState = feeling; feels = 0;
    LiSetLoggingCallback(line);
    logLine("moonlight: %dx%d at %d, %d kbit/s, %s%s", width, c.height, c.fps, s.bitrate, surround ? "7.1" : "stereo", hdr ? ", HDR if it has it" : ""); if (stop_) return;
    if (const int bad = LiStartConnection(&i, &s, &l, &d, &o, nullptr, 0, nullptr, 0)) { logLine("moonlight: not connected: %d", bad); live->end(&tr::liveLost); } else started_ = true;
}
void Moonlight::leave() {
    if (starter_.joinable()) { stop_ = true; while (starting_) { LiInterruptConnection(); std::this_thread::sleep_for(std::chrono::milliseconds(20)); } starter_.join(); stop_ = false; }
    if (started_) { reached = false; LiStopConnection(); started_ = false; if (rumble) for (int p = 0; p < 4; ++p) rumble(p, 0, 0); uint8_t c[dualsense::kSize]; const uint8_t off = 0, none[11] = {}; if (triggers && dualsense::commands(&off, none, &off, none, c)) for (int p = 0; p < 4; ++p) triggers(p, c); }
    if (live) live->close();
}
// the fingers on the touch pad as they come, move and go; and how the controller moves, once the PC has asked for it
void Moonlight::feel(int pad, const LivePad &from, const LivePad &to) {
    const auto find = [](const LivePad &p, int id) { for (int i = 0; i < p.touches; ++i) if (p.touch[i].id == id) return i; return -1; };
    for (int i = 0; i < from.touches; ++i) if (find(to, from.touch[i].id) < 0) LiSendControllerTouchEvent(uint8_t(pad), LI_TOUCH_EVENT_UP, uint32_t(from.touch[i].id), from.touch[i].x, from.touch[i].y, 0);
    for (int i = 0; i < to.touches; ++i) { const auto &t = to.touch[i]; const int k = find(from, t.id); if (k < 0 || from.touch[k].x != t.x || from.touch[k].y != t.y) LiSendControllerTouchEvent(uint8_t(pad), k < 0 ? LI_TOUCH_EVENT_DOWN : LI_TOUCH_EVENT_MOVE, uint32_t(t.id), t.x, t.y, 1); }
    const uint32_t f = feels >> (pad * 2); if (!to.here) return;
    if (f & 1) LiSendControllerMotionEvent(uint8_t(pad), LI_MOTION_TYPE_ACCEL, to.pull[0], to.pull[1], to.pull[2]);
    if (f & 2) LiSendControllerMotionEvent(uint8_t(pad), LI_MOTION_TYPE_GYRO, to.turn[0], to.turn[1], to.turn[2]);
}
int Moonlight::ping() const { uint32_t ms = 0, swing = 0; return !reached ? -1 : LiGetEstimatedRttInfo(&ms, &swing) ? int(ms) : 0; }
void Moonlight::pads(const LivePad *pads, int count) {
    if (!reached) return;
    uint32_t mask = 0; for (int p = 0; p < std::min(count, 4); ++p) if (pads[p].here) mask |= 1u << p;
    const auto axis = [](float v) { return short(std::lround(std::clamp(v, -1.f, 1.f) * 32767)); }; const auto pull = [](float v) { return uint8_t(std::lround(std::clamp(v, 0.f, 1.f) * 255)); };
    static const std::pair<uint32_t, int> names[] = { { PAD_CROSS, A_FLAG }, { PAD_CIRCLE, B_FLAG }, { PAD_SQUARE, X_FLAG }, { PAD_TRIANGLE, Y_FLAG }, { PAD_UP, UP_FLAG }, { PAD_DOWN, DOWN_FLAG }, { PAD_LEFT, LEFT_FLAG }, { PAD_RIGHT, RIGHT_FLAG }, { PAD_L1, LB_FLAG }, { PAD_R1, RB_FLAG }, { PAD_L3, LS_CLK_FLAG }, { PAD_R3, RS_CLK_FLAG }, { PAD_OPTIONS, PLAY_FLAG }, { kPadSelect, BACK_FLAG }, { kPadGuide, SPECIAL_FLAG }, { PAD_TOUCH_PAD, TOUCHPAD_FLAG } };
    for (int p = 0; p < 4; ++p) {
        LivePad now1 = p < count && pads[p].here ? pads[p] : LivePad{}; const bool was = arrived_ & 1u << p, is = mask & 1u << p; if (!was && !is) continue;
        if (!was) { int all = 0; for (const auto &n : names) all |= n.second; LiSendControllerArrivalEvent(uint8_t(p), uint16_t(mask), LI_CTYPE_PS, uint32_t(all), LI_CCAP_ANALOG_TRIGGERS | LI_CCAP_RUMBLE | LI_CCAP_TOUCHPAD | LI_CCAP_ACCEL | LI_CCAP_GYRO); arrived_ |= 1u << p; }
        LivePad &o = last_[p]; if (is) feel(p, o, now1);
        std::memcpy(o.touch, now1.touch, sizeof(o.touch)); o.touches = now1.touches;
        if (was && is && o.buttons == now1.buttons && o.lx == now1.lx && o.ly == now1.ly && o.rx == now1.rx && o.ry == now1.ry && o.l2 == now1.l2 && o.r2 == now1.r2) continue;
        int f = 0; for (const auto &n : names) if (now1.buttons & n.first) f |= n.second;
        LiSendMultiControllerEvent(uint8_t(p), short(mask), f, pull(now1.l2), pull(now1.r2), axis(now1.lx), axis(-now1.ly), axis(now1.rx), axis(-now1.ry)); o = now1; if (!is) arrived_ &= ~(1u << p);
    }
}

}  // namespace vey
