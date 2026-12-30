// live_test FOLDER HOST_LOG [chip]
// Moonlight against a made-up PC (tests/live): found, paired, its games, and played: the pictures at their time, the sound, what the controller does,
// pictures that get lost, and a decoder that gives up or hangs.
#include "../app/live/moonlight.h"
#include "../app/media/net.h"
#include "../ps5/src/platform.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>
extern "C" {
#include <libavutil/frame.h>
}

namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::printf("     "); std::vprintf(f, a); va_end(a); std::puts(""); } }
using namespace vey;
static int wrong = 0;
static void check(bool ok, const char *what, const std::string &got = "") { std::printf("%s %s %s\n", ok ? "ok  " : "FAIL", what, got.c_str()); wrong += !ok; std::fflush(stdout); }
static std::string num(double v) { char t[32]; std::snprintf(t, sizeof(t), "%.2f", v); return t; }
static int numberIn(const AVFrame *f) { int n = 0; for (int i = 0; i < 12; ++i) if (f->data[0][16 * f->linesize[0] + f->width * (2 * i + 1) / 24] > 128) n |= 1 << i; return n; }
static std::string text(const std::string &p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
struct Room : ChipRoom { std::vector<std::vector<uint8_t>> b; bool make(size_t bytes, int count, uint8_t **at) override { if (b.size() < size_t(count) || b[0].size() < bytes + 0x4000) b.assign(size_t(count), std::vector<uint8_t>(bytes + 0x4000)); for (int i = 0; i < count; ++i) at[i] = reinterpret_cast<uint8_t *>((reinterpret_cast<uintptr_t>(b[size_t(i)].data()) + 0x3fff) & ~uintptr_t(0x3fff)); return true; } };

struct Seat {                                          // a screen of 120 Hz, a sound card and a controller
    Moonlight &m; Live &l; int of = 2; LivePad pad; int shown = 0, between = 0, back = 0, jumps = 0, last = -1; double beepEvery = 0; std::vector<double> beeps; std::vector<std::vector<double>> loud = std::vector<std::vector<double>>(400, std::vector<double>(8)); int64_t samples = 0; bool quiet = true; double t = 0;
    void go(double seconds, bool smooth = true) {
        auto next = std::chrono::steady_clock::now();
        for (int i = 0; i < int(seconds * 120); ++i) {
            next += std::chrono::microseconds(8333); std::this_thread::sleep_until(next); Player::Moment x; pad.here = true; m.pads(&pad, 1);
            if (l.moment(120, smooth, x)) { const int n = numberIn(x.from); ++shown; if (x.to) { ++between; if ((numberIn(x.to) - n + 480) % 480 != 1) ++jumps; } if (last >= 0 && (n - last + 480) % 480 > 240) ++back; last = n; }
            for (t += 1 / 120.; double(samples) < t * 48000;) { int16_t s[256 * 8] = {}; l.audio(s, 256, of); double e = 0; for (int j = 0; j < 256 * of; ++j) { loud[size_t(std::min(t * 10, 399.))][size_t(j % of)] += double(s[j]) * s[j]; e += double(s[j]) * s[j]; } const bool q = e < 1e8; if (quiet && !q && (beeps.empty() || double(samples) / 48000 - beeps.back() > .3)) beeps.push_back(double(samples) / 48000); quiet = q; samples += 256; }
        }
    }
};
static bool until(const std::function<bool()> &f, double seconds) { for (int i = 0; i < int(seconds * 100) && !f(); ++i) usleep(10000); return f(); }

int main(int argc, char **argv) {
    const std::string dir = argv[1], log = argv[2]; const bool chip = argc > 3; net::start(""); Room room; Live live; if (chip) live.room = &room;
    std::atomic<int> shook{ 0 }, pushed{ 0 };
    { Moonlight m; m.live = &live; m.rumble = [&](int p, float a, float b) { if (!p && a > .99f && b > .49f) ++shook; }; m.triggers = [&](int p, const uint8_t *c) { if (!p && c[0] == 1 && c[8] == 4 && c[16] == 8 && c[17] == 8 && c[18] == 4) ++pushed; };
      m.open(dir); check(until([&] { return m.view().items.size() == 2; }, 12), "the PC is found on the network"); check(m.view().items[0].kind == Moonlight::Item::Found && m.view().items[0].name == "Gaming PC", "by its name", m.view().items[0].name);
      setenv("VEYAMUX_PIN", "0000", 1); m.enter(0); check(until([&] { return m.view().message != nullptr; }, 20) && m.view().message == &tr::moonWrongPin, "the wrong digits", m.view().message ? m.view().message->in[0] : ""); check(m.view().items.empty(), "show nothing");
      setenv("VEYAMUX_PIN", "2468", 1); m.back(); until([&] { return !m.view().busy; }, 5); m.refresh(); until([&] { return !m.view().busy; }, 10); m.enter(0); check(until([&] { return m.view().items.size() == 3; }, 20), "paired, and its games are there"); if (m.view().items.size() != 3) return 1;
      check(m.view().items[1].name == "Under & Over", "with their names", m.view().items[1].name); m.want(1); check(until([&] { return !m.view().items[1].pictureFile.empty(); }, 8) && text(m.view().items[1].pictureFile).find("PNG") == 1, "and pictures");
      struct stat s{}; stat((dir + "/pcs.json").c_str(), &s); check((s.st_mode & 0777) == 0600, "the keys are for VeyAmux only"); }
    Moonlight m; m.live = &live; m.rumble = [&](int p, float a, float b) { if (!p && a > .99f && b > .49f) ++shook; }; m.triggers = [&](int p, const uint8_t *c) { if (!p && c[0] == 1 && c[8] == 4 && c[16] == 8 && c[17] == 8 && c[18] == 4) ++pushed; };
    m.open(dir); check(until([&] { return m.view().items.size() == 2 && m.view().items[0].online; }, 10) && m.view().items[0].paired, "still paired the next time"); m.enter(0); until([&] { return m.view().items.size() == 3; }, 8);
    {   check(m.play(0, { 720, 60, 0 }, false), "a game is started"); check(until([&] { return live.state() != Live::State::Opening; }, 15) && live.state() == Live::State::Playing, "it plays", live.error() ? live.error()->in[0] : ""); Seat x{ m, live }; x.go(.5); x.shown = x.between = x.jumps = x.back = 0;
        x.pad.buttons = PAD_CROSS | kPadGuide; x.pad.lx = 1; x.pad.ly = -1; x.pad.l2 = .5f; x.pad.turn[1] = 12.5f; x.pad.touches = 1; x.pad.touch[0] = { .25f, .5f, 7 }; x.go(.5); x.pad.touch[0].x = .75f; x.go(.5); x.pad = {}; x.go(3.5); const Live::Info i = live.info(); check(i.chip == chip, "decoded where it should be", i.codec);
        check(x.shown > 530, "a picture for every refresh", std::to_string(x.shown)); check(x.between > x.shown * 3 / 10, "every other one is made", std::to_string(x.between)); check(x.jumps <= x.between / 50 && x.back == 0, "between two that follow each other, and never back", std::to_string(x.jumps) + " " + std::to_string(x.back));
        check(i.fps > 55 && i.fps < 65, "60 come in a second", num(i.fps)); check(i.waitMs < 45, "ms from the network to the screen", num(i.waitMs) + ", decoding " + num(i.decodeMs)); check(i.lost == 0, "nothing lost", std::to_string(i.lost)); check(m.ping() >= 0, "the way there and back");
        bool even = x.beeps.size() >= 3; for (size_t k = 1; k < x.beeps.size(); ++k) even &= std::fabs(x.beeps[k] - x.beeps[k - 1] - 1) < .06; check(even, "the sound beeps every second", std::to_string(x.beeps.size()));
        x.shown = x.between = 0; x.go(.6, false); check(x.between == 0 && x.shown > 60, "without the ones in between"); check(shook > 0 && pushed > 0, "the controller shakes, and its trigger pushes back", std::to_string(shook) + " " + std::to_string(pushed));
        const auto from = std::chrono::steady_clock::now(); m.leave(); check(std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < 3 && live.state() == Live::State::Closed, "left"); usleep(400000);
        const std::string l = text(log); check(l.find("WRONG") == std::string::npos && l.find("pad 0 00001400 128 0 32767 32767") != std::string::npos, "the PC got what the controller did"); check(l.find("touch 0 1 7 0.25 0.50") != std::string::npos && l.find("touch 0 3 7 0.75 0.50") != std::string::npos && l.find("touch 0 2 7 0.75 0.50") != std::string::npos, "a finger on the touch pad: down, along, up"); check(l.find("motion 0 2 0.00 12.50 0.00") != std::string::npos && l.find("motion 0 1") == std::string::npos, "how the controller turns, as the PC asked for it"); check(l.find("pad 0 00000000 0 0 0 0") != std::string::npos && l.find("left") != std::string::npos, "and that it was let go"); }
    until([&] { return !m.view().busy; }, 5); check(!m.play(9, {}, false), "nothing to play there"); m.play(1, { 720, 60, 0 }, false); until([&] { return live.state() == Live::State::Ended; }, 8); check(live.error() == &tr::moonOther, "another game while one runs"); m.leave();
    m.quitGame(); until([&] { return m.view().running.empty() && !m.view().busy; }, 8); check(m.view().running.empty(), "quit from here");
    {   m.play(2, { 720, 60, 0 }, true); until([&] { return live.state() != Live::State::Opening; }, 15); Seat x{ m, live, 8 }; const double at = 0; (void)at; x.go(9.5); check(live.surround(), "in 7.1"); static const int place[8] = { 0, 1, 2, 3, 6, 7, 4, 5 }; int order[8], k = 0, before = -1; bool alone = true;
        for (const auto &l : x.loud) { int most = 0; double all = 0; for (int c = 0; c < 8; ++c) { all += l[size_t(c)]; if (l[size_t(c)] > l[size_t(most)]) most = c; } if (all < 3e10 || l[size_t(most)] < .97 * all) { alone &= all < 3e10 || k > 0; continue; } if (most != before && k < 8) order[k++] = before = most; }
        int first = 0; while (first < 8 && place[first] != order[0]) ++first; bool right = k == 8 && alone; for (int c = 0; c < k; ++c) right &= order[c] == place[(first + c) % 8]; std::string s; for (int c = 0; c < k; ++c) s += std::to_string(order[c]) + " "; check(right, "every speaker where it belongs", s);
        const Live::Info i = live.info(); check(i.lost >= 2, "pictures get lost on the way", std::to_string(i.lost)); const std::string l = text(log); check(l.find("key picture") != std::string::npos, "a key picture is asked for"); x.shown = x.back = 0; x.go(.3); check(live.state() == Live::State::Playing && x.shown > 30, "and it goes on"); m.leave(); m.quitGame(); until([&] { return !m.view().busy; }, 8); }
    if (chip) {
        setenv("VEYAMUX_CHIP_FAIL", "40", 1); m.play(0, { 720, 60, 0 }, false); until([&] { return live.state() != Live::State::Opening; }, 15); { Seat x{ m, live }; x.go(4); unsetenv("VEYAMUX_CHIP_FAIL"); x.shown = 0; x.go(1); check(live.state() == Live::State::Playing && !live.info().chip && x.shown > 100 && live.info().fps > 50, "a chip that gives up: FFmpeg goes on"); } m.leave();
        setenv("VEYAMUX_CHIP_HANG", "20", 1); m.play(0, { 720, 60, 0 }, false); until([&] { return live.state() != Live::State::Opening; }, 15); { Seat x{ m, live }; x.go(1); const auto from = std::chrono::steady_clock::now(); m.leave(); check(std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < 6 && ChipDecoder::given(), "a chip that hangs is left behind"); }
    }
    m.play(0, { 720, 60, 0 }, false); usleep(150000); m.leave(); check(live.state() == Live::State::Closed, "left while it starts"); m.back(); check(!m.view().inPc, "back at the PCs"); m.forget(0); check(text(dir + "/pcs.json").find("Gaming PC") == std::string::npos, "a PC that is removed is gone");
    std::printf("%s\n", wrong ? "FAILED" : "all right"); std::fflush(stdout); if (chip) _exit(wrong != 0);
    return wrong != 0;
}
