// online_test FOLDER CORE SERVER_LOG
// RetroAchievements against a made-up server (VEYAMUX_RA), and netplay between two processes that each run the real RetroPlayer with a made-up core.
#include "../app/retro.h"
#include "../app/media/net.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
extern "C" void say(const char *f, ...) { va_list a; va_start(a, f); std::printf("     "); std::vprintf(f, a); va_end(a); std::puts(""); }
using namespace vey;
static int wrong = 0; static std::string dir, core;
static void check(bool ok, const char *what, const std::string &got = "") { std::printf("%s %s %s\n", ok ? "ok  " : "FAIL", what, got.c_str()); wrong += !ok; std::fflush(stdout); }
static std::string text(const std::string &p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

struct Seat {                                          // a player with a screen: about 60 Hz, faster when `quick`
    RetroPlayer p; std::vector<std::pair<const Text *, std::string>> said; int seen = 0;
    explicit Seat(const std::string &name, const RaAccount *a = nullptr, bool rewind = false) {
        const std::string d = dir + "/" + name; for (const std::string &x : { d, d + "/save", d + "/state", d + "/temp" }) mkdir(x.c_str(), 0777);
        RetroGame g; g.core = core; g.rom = dir + "/game.nes"; g.title = "Made up"; g.systemDir = g.optionsDir = d; g.saveDir = d + "/save"; g.stateDir = d + "/state"; g.tempDir = d + "/temp"; g.system = "nes"; g.rewind = rewind; if (a) { g.raUser = a->user(); g.raToken = a->token(); }
        p.open(g); for (int i = 0; i < 1000 && p.state() == RetroPlayer::State::Loading; ++i) nap(5);
    }
    void go(double seconds, uint32_t buttons, const std::function<bool()> &until = {}, int ms = 8) {
        RetroPlayer::Frame f; for (int i = 0; i < int(seconds * 1000 / ms) && !(until && until()); ++i) {
            RetroPad pad; pad.buttons = i / 7 % 3 ? buttons : buttons >> 1; pad.lx = float(i % 50) / 50; p.pads(&pad, 1); p.refresh(1000. / ms); nap(ms); seen += p.take(f); int16_t s[800]; p.audio(s, 400);
            for (RetroPlayer::Note n = p.message(); n.text; n = p.message()) { said.emplace_back(n.text, n.extra); std::printf("     [%d] %s%s\n", getpid(), n.text->in[0], n.extra.c_str()); }
        }
    }
    bool heard(const Text &t, const std::string &part = "") const { for (const auto &s : said) if (s.first == &t && s.second.find(part) != std::string::npos) return true; return false; }
};

static void account(const std::string &log) {
    const std::string file = dir + "/account"; const auto wait = [](RaAccount &a) { for (int i = 0; i < 2000 && a.busy(); ++i) nap(5); };
    { RaAccount a; a.open(file); a.signIn("Bit & Wolf", "wrong"); wait(a); check(a.user().empty() && a.error().find("Invalid") == 0, "a wrong password", a.error()); check(access(file.c_str(), F_OK) != 0, "and nothing is kept");
      a.signIn("Bit & Wolf", "pas+s & ø%"); wait(a); check(a.user() == "Bit & Wolf" && a.token() == "token-1" && a.error().empty(), "signed in", a.error()); struct stat s{}; stat(file.c_str(), &s); check((s.st_mode & 0777) == 0600 && text(file).find("pas") == std::string::npos, "only for VeyAmux to read, without the password"); }
    RaAccount a; a.open(file); check(a.user() == "Bit & Wolf" && a.token() == "token-1", "and there next time");
    { Seat s("ra", &a); check(s.p.state() == RetroPlayer::State::Running, "the game runs", s.p.error());
      s.go(12, 0, [&] { return s.heard(tr::raUnlocked); }); check(s.heard(tr::raSoFar, "1 / 3"), "what was earned before"); check(s.heard(tr::raUnlocked, "Two seconds (5)"), "an achievement is unlocked");
      s.go(6, 0, [&] { return s.p.state() != RetroPlayer::State::Running; }); s.p.saveState(); s.go(3, 0, [&] { return s.heard(tr::saved); }); s.p.loadState(); s.go(3, 0, [&] { return s.heard(tr::loaded); }); check(s.heard(tr::saved) && s.heard(tr::loaded), "saved states work beside it");
      check(!text(dir + "/ra/state/game.fake.state.achievements").empty(), "with the progress beside the state");
      s.p.pause(true); s.go(1, 0); s.p.pause(false); s.go(.5, 0); s.p.close(); }
    const std::string l = text(log); check(l.find("awardachievement") != std::string::npos && l.find("\"h\": \"0\"") != std::string::npos, "the server heard of it, in softcore"); check(l.find("/dorequest.php?") == std::string::npos && l.find("VeyAmux/") != std::string::npos, "nothing secret in an address");
    { std::ofstream f(file); f << "Bit & Wolf\nold\n"; } RaAccount old; old.open(file); { Seat s("ra", &old); s.go(3, 0, [&] { return s.heard(tr::raAgain); }); check(s.heard(tr::raAgain), "a key that is no longer good"); }
    old.signOut(); check(old.user().empty() && access(file.c_str(), F_OK) != 0, "signed out");
}

static std::map<uint32_t, uint64_t> log(const std::string &file) { std::ifstream f(file); std::map<uint32_t, uint64_t> m; uint32_t n; uint64_t s; while (f >> n >> s) m[n] = s; return m; }
static void backwards() {
    setenv("FAKE_LOG", (dir + "/back.txt").c_str(), 1);
    { Seat s("back", nullptr, true); s.go(3, 0x21); s.p.saveState(4); s.go(2, 0, [&] { return s.heard(tr::saved); }); auto l = s.p.slots(); check(l.size() == 9 && l[4].used && !l[0].used && l[4].when > 1700000000, "saved in the fifth place");
      const std::string first = l[4].picture, bmp = text(first); int w = 0, h = 0, n = 0; stbi_uc *px = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bmp.data()), int(bmp.size()), &w, &h, &n, 3); check(px && h == 240 && w >= 80 && w <= 480, "with its picture", std::to_string(w) + " x " + std::to_string(h)); stbi_image_free(px);
      s.said.clear(); s.go(.3, 0x21); s.p.saveState(4); s.go(2, 0, [&] { return s.heard(tr::saved); }); l = s.p.slots(); check(!l[4].picture.empty() && l[4].picture != first && access(first.c_str(), F_OK) != 0, "a new one takes the old one's place");
      s.go(1, 0x21); const int seen = s.seen; s.p.rewind(true); s.go(.7, 0x21); s.p.rewind(false); check(s.seen > seen + 15, "going back is seen", std::to_string(s.seen - seen)); s.go(.5, 0x21);
      s.p.loadState(4); s.go(2, 0, [&] { return s.heard(tr::loaded); }); check(s.heard(tr::loaded), "and the fifth place is there"); s.p.keepBack(false); s.go(.2, 0); s.p.rewind(true); s.go(.3, 0); s.p.rewind(false); s.p.close(); }
    std::ifstream f(dir + "/back.txt"); uint32_t n, most = 0, down = 0, last = 0, low = 0; uint64_t sum; std::map<uint32_t, uint64_t> was; int same = 0, other = 0; while (f >> n >> sum) { if (n < last) { ++down; low = n; const auto i = was.find(n); (i != was.end() && i->second == sum ? same : other)++; } was[n] = sum; most = std::max(most, n); last = n; }
    check(down > 15 && low && low < most, "the pictures count down", std::to_string(down)); (void)same; (void)other;
}

static void together() {
    const int port = 20000 + getpid() % 20000; std::fflush(stdout); const pid_t other = fork();
    if (other == 0) {                                  // player 2, with a game of its own that has run for a while
        setenv("FAKE_LOG", (dir + "/two.txt").c_str(), 1); { Seat s("two"); s.go(1.2, 0x100); s.p.join("127.0.0.1", port); s.go(9, 0x2a1, [&] { return s.heard(tr::netYouJoined); }); check(s.heard(tr::netYouJoined), "player 2 is in"); s.go(5, 0x2a1); check(s.p.net() == Netplay::Playing && s.p.ping() < 100, "and still there", std::to_string(s.p.ping()) + " ms");
          s.p.loadState(); s.go(1, 0x13); check(s.heard(tr::netNotNow), "no states while two play"); }
        check(text(dir + "/two/save/game.srm").empty() && text(dir + "/two/state/game.fake.auto").empty(), "the host's game is not kept over one's own"); std::fflush(stdout); _exit(wrong);
    }
    setenv("FAKE_LOG", (dir + "/one.txt").c_str(), 1); { Seat s("one"); s.go(.3, 1); s.p.host(port); s.go(12, 0x51, [&] { return s.heard(tr::netJoined); }); check(s.heard(tr::netJoined), "player 1 hears of it"); s.go(3, 0x51); s.p.pause(true); s.go(.5, 0x51); check(!s.p.paused(), "one does not stop the other");
      s.go(9, 0x33, [&] { return s.heard(tr::netLeft) || s.heard(tr::netClosed); }); check(s.heard(tr::netLeft), "player 2 left"); const int seen = s.seen; s.go(1, 0); check(s.seen > seen + 20, "and the game goes on alone", std::to_string(s.seen - seen)); s.p.netStop(); s.go(.2, 0); check(s.p.net() == Netplay::Off, "stopped"); }
    int r = 0; waitpid(other, &r, 0); wrong += !WIFEXITED(r) || WEXITSTATUS(r); check(!text(dir + "/one/save/game.srm").empty(), "the host's save is kept");
    const auto a = log(dir + "/one.txt"), b = log(dir + "/two.txt"); int same = 0, differ = 0; uint32_t first = 0; for (const auto &x : b) if (const auto i = a.find(x.first); i != a.end()) { if (i->second == x.second) { ++same; } else { ++differ; first = std::max(first, x.first); } }
    check(same > 250 && differ < 90 && first < 100, "both ran the same pictures", std::to_string(same) + " alike, the last other one is " + std::to_string(first));
}

int main(int, char **argv) {
    dir = argv[1]; core = argv[2]; mkdir(dir.c_str(), 0777); { std::ofstream f(dir + "/game.nes", std::ios::binary); std::string d(16 + 16384 + 8192, '\1'); d.replace(0, 6, std::string("NES\x1a\1\1", 6)); f << d; }
    net::start(""); account(argv[3]); backwards(); together(); std::printf("%s\n", wrong ? "FAILED" : "all right"); return wrong != 0;
}
