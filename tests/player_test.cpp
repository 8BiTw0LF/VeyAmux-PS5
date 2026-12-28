// player_test FOLDER [ADDRESS] [chip]
// The player against films made here: the right picture at the right time, sound that fits it, seeking, subtitles, and a server that breaks off.
#include "../app/media/player.h"

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <unistd.h>
extern "C" {
#include <libavutil/frame.h>
}

namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::vprintf(f, a); va_end(a); std::puts(""); } }
using namespace vey;
static int wrong = 0;
static void check(bool ok, const char *what, double got = 0) { std::printf("%s %s (%.3f)\n", ok ? "ok  " : "FAIL", what, got); wrong += !ok; std::fflush(stdout); }
// the films' pictures carry their number as 12 light or dark fields along the top
static int numberIn(const AVFrame *f) { int n = 0; const bool high = f->format == AV_PIX_FMT_P010LE, deep = high || f->format == AV_PIX_FMT_YUV420P10LE || f->format == AV_PIX_FMT_YUV422P10LE; for (int i = 0; i < 12; ++i) { const int x = f->width * (2 * i + 1) / 24, y = 16, v = deep ? reinterpret_cast<const uint16_t *>(f->data[0] + y * f->linesize[0])[x] >> (high ? 8 : 2) : f->data[0][y * f->linesize[0] + x]; if (v > 128) n |= 1 << i; } return n; }

struct Room : ChipRoom {                               // as the graphics memory: the same pieces for every film
    std::vector<std::vector<uint8_t>> b; bool make(size_t bytes, int count, uint8_t **at) override { if (b.size() < size_t(count) || b[0].size() < bytes + 0x4000) b.assign(size_t(count), std::vector<uint8_t>(bytes + 0x4000)); for (int i = 0; i < count; ++i) at[i] = reinterpret_cast<uint8_t *>((reinterpret_cast<uintptr_t>(b[size_t(i)].data()) + 0x3fff) & ~uintptr_t(0x3fff)); return true; }
};
static void chipTest(const std::string &dir, Room &room);
struct Run {                                           // a 120 Hz screen and the sound card
    Player &p; double t = 0; double beep = -1; int64_t samples = 0; double worst = 0, gone = 0; int pairs = 0, moments = 0, jumps = 0; double rate = 0;
    std::chrono::steady_clock::time_point next = std::chrono::steady_clock::now();
    void go(double seconds, bool measure = true) {
        for (int i = 0; i < int(seconds * 120); ++i) {
            next += std::chrono::microseconds(8333); std::this_thread::sleep_until(next); Player::Moment m; const bool there = p.moment(1 / 120., m);
            if (there && !p.waiting() && !p.paused() && measure) {
                const int n = numberIn(m.from); worst = std::max(worst, std::fabs(p.position() - (n + m.part) / rate) * rate); ++moments; pairs += m.to != nullptr;
                if (m.to && numberIn(m.to) != n + 1) ++jumps;
            }
            if (p.waiting()) gone += 1 / 120.;
            for (t += 1 / 120.; double(samples) < t * 48000;) { int16_t s[512] = {}; p.audio(s, 256); samples += 256; for (int j = 0; j < 512; ++j) if (std::abs(int(s[j])) > 6000 && beep < 0) beep = p.position(); }
        }
    }
};
static bool until(Player &p, Player::State s, double seconds) { for (int i = 0; i < int(seconds * 100) && p.state() != s; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10)); return p.state() == s; }

int main(int argc, char **argv) {
    const std::string dir = argv[1], web = argc > 2 && argv[2][0] ? argv[2] : ""; net::start(""); Room room; const bool chip = argc > 3; if (chip) chipTest(dir, room);
    { Player p; p.open(dir + "/none.mkv", {}, 0); check(until(p, Player::State::Failed, 5) && !p.error().empty(), "a film that is not there"); }
    { Player p; p.open(dir + "/text.srt", {}, 0); check(until(p, Player::State::Failed, 5), "a file without a picture"); }
    for (const char *name : { "h264.mkv", "hevc10.mkv", "av1.mp4", "h264.ts", "open.mkv", "vp9.webm" }) {
        std::printf("-- %s\n", name); const double off = std::strcmp(name, "h264.ts") == 0 ? .6 : .02;      // (its sound begins a little before its picture)
        Player p; if (chip) p.room = &room; p.open((web.empty() ? dir : web) + "/" + name, {}, 0); check(until(p, Player::State::Playing, 20), "it opens"); if (p.state() != Player::State::Playing) continue;
        check(p.info().chip == (chip && std::strcmp(name, "av1.mp4") != 0), "decoded where it should be"); Run r{ p }; r.rate = p.info().rate; r.go(4); check(r.moments > 300, "it runs", r.moments); check(r.worst < off, "every moment lies between the right pictures", r.worst); check(r.jumps == 0 && r.pairs > r.moments - 5, "the two are neighbours", r.jumps);
        check(std::fabs(r.beep - 2) < .06, "the sound's beep at 2 s comes with the picture", r.beep);
        check(p.duration() > 9.9 && p.duration() < 10.2, "its length", p.duration());
        r.worst = r.gone = 0; r.jumps = 0; r.beep = -1; p.seek(7.3); r.go(.4, false); const double at = p.position(); r.go(1.4); check(at >= 7.29 && at < 8, "seeking ahead", at); check(r.worst < off && !r.jumps, "and the pictures fit there", r.worst); check(std::fabs(r.beep - 8) < .06, "and so does the sound", r.beep);
        p.seek(1.2); r.go(.4, false); r.worst = 0; r.go(.3); check(p.position() > 1.2 && p.position() < 2.2 && r.worst < off, "and back", p.position());
        p.pause(true); r.go(.2, false); const double still = p.position(); r.go(.5); check(p.position() == still, "a pause stands still", still); p.seek(5); r.go(.4, false); Player::Moment m; p.moment(0, m); check(m.from && std::abs(numberIn(m.from) - int(std::lround(5 * r.rate))) <= (off > .1), "seeking in a pause shows that picture", m.from ? numberIn(m.from) : -1); p.pause(false);
        for (int i = 0; i < 30; ++i) { p.seek(double(i * 7 % 10)); r.go(.02, false); } r.go(.6, false); check(p.position() >= 3 && p.position() < 4.2, "many seeks after each other end at the last", p.position());
        if (std::strcmp(name, "h264.mkv") == 0) {
            check(p.sounds().size() == 2 && p.subtitles().size() == 1, "two sounds and a subtitle"); if (p.subtitles().size() == 1) { p.setSubtitle(0); p.seek(3); r.go(.6, false); check(p.line() == "Hej, verden\nto linjer", "the subtitle at its time"); r.go(1.2, false); check(p.line().empty(), "and gone after it"); }
            std::ifstream f(dir + "/text.srt"); p.addSubtitle("DA", std::string(std::istreambuf_iterator<char>(f), {})); check(p.subtitles().size() == 2, "a subtitle file beside it"); p.setSubtitle(1); p.seek(3.2); r.go(.4, false); check(p.line() == "Hej, verden\nto linjer", "and its line");
            p.seek(1); r.go(.2, false); r.beep = -1; p.setSound(1); r.go(2.6, false); check(p.sound() == 1 && std::fabs(r.beep - 3) < .06, "the other sound (its beep is at 3 s)", r.beep);
        }
        p.seek(9.2); r.go(1.6, false); check(p.state() == Player::State::Ended, "it ends"); p.seek(4); r.go(.5, false); check(p.state() == Player::State::Playing && p.position() > 4, "and can be taken back", p.position());
        const auto from = std::chrono::steady_clock::now(); p.close(); check(std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < .5, "it closes at once");
    }
    for (const char *name : { "rle.mov", "prores.mov", "grey.mkv", "old.wmv", "divx.avi", "packed.mov" }) {
        std::printf("-- %s\n", name); Player p; if (chip) p.room = &room; p.open(dir + "/" + name, {}, 0); check(until(p, Player::State::Playing, 20) && !p.info().chip, "a rarer kind opens"); if (p.state() != Player::State::Playing) continue;
        Run r{ p }; r.rate = p.info().rate; r.go(3); check(r.moments > 200 && r.worst < (name[0] == 'o' ? 1.1 : .1) && !r.jumps, "with the right pictures", r.worst); check(std::fabs(r.beep - 2) < .08, "and its sound", r.beep);
    }
    // an even pace: a picture every four refreshes (five at 24), though the file rounds its times and the sound's clock is not the screen's
    for (const char *name : { "vp9.webm", "h264.mkv" }) {
        Player p; if (chip) p.room = &room; p.open(dir + "/" + name, {}, 0); check(until(p, Player::State::Playing, 20), name); const int want = int(std::lround(120 / p.info().rate)); int64_t number = 0; int held = 0, odd = 0, seen = 0; double samples = 0, part = -1; int uneven = 0;
        auto next = std::chrono::steady_clock::now(); for (int i = 0; i < 960; ++i) {
            next += std::chrono::nanoseconds(8341667); std::this_thread::sleep_until(next); Player::Moment m; const bool there = p.moment(1 / 119.88, m, 120); for (; samples < i * 400.4; samples += 256) { int16_t s[512] = {}; p.audio(s, 256); }
            if (!there || p.waiting()) continue;
            if (m.number != number) { if (++seen > 3) odd += held != want; number = m.number; held = 0; part = -1; } if (m.to) { uneven += m.part <= part; part = m.part; } ++held;
        }
        check(seen > 150 && odd <= 4 && uneven <= 2, "each picture stays as long as the others", seen * 100 + odd * 10 + uneven);
    }
    // surround: each speaker of the film is heard where it stands, in the console's order (front left, right, middle, low, side left, right, back left, right)
    for (const char *name : { "wide.mkv", "six.mkv" }) for (const int way : { 0, 1, 2 }) {          // 0 eight speakers, 1 two, 2 headphones
        const bool wide = name[0] == 'w'; const int of = way == 0 ? 8 : 2, n = wide ? 8 : 6; Player p; if (chip) p.room = &room; p.open((web.empty() ? dir : web) + "/" + name, {}, 0); if (!until(p, Player::State::Playing, 20)) { check(false, "it opens"); continue; }
        std::vector<std::vector<double>> loud(size_t(n), std::vector<double>(8)); auto next = std::chrono::steady_clock::now(); int64_t samples = 0;
        for (int i = 0; i < n * 120 + 20; ++i) {
            next += std::chrono::microseconds(8333); std::this_thread::sleep_until(next); Player::Moment m; p.moment(1 / 120., m);
            for (; double(samples) < (i + 1) * 400.; samples += 256) { int16_t s[256 * 8] = {}; const double at = p.position(); p.audio(s, 256, of, way == 2); const int k = int(at); if (k < n && at - k > .2 && at - k < .8) for (int j = 0; j < 256 * of; ++j) loud[size_t(k)][size_t(j % of)] += double(s[j]) * s[j]; }
        }
        check(p.surround(), name); static const int place[8] = { 0, 1, 2, 3, 6, 7, 4, 5 }, six[6] = { 0, 1, 2, 3, 4, 5 }; bool right = true;
        for (int k = 0; k < n; ++k) { const auto &l = loud[size_t(k)]; const int want = (wide ? place : six)[k]; double rest = 0; for (int c = 0; c < of; ++c) if (c != want) rest = std::max(rest, l[size_t(c)]); std::printf("     %s, speaker %d:", name, k); for (int c = 0; c < of; ++c) std::printf(" %.0f", std::sqrt(l[size_t(c)] / 28800)); std::puts("");
            if (way == 0) right &= l[size_t(want)] > 1e9 && l[size_t(want)] > 1000 * rest; else if (k == 3) right &= way == 1 || l[0] > 1e8; else if (k == 2) right &= l[0] > 1e8 && std::fabs(l[0] / l[1] - 1) < .05; else right &= l[size_t(k & 1)] > 1e8 && l[size_t(k & 1)] > 1.3 * l[size_t(~k & 1)]; }
        check(right, way == 0 ? "every speaker where it belongs" : way == 1 ? "all of it in two speakers" : "and around the head"); p.close();
    }
    { Player p; if (chip) p.room = &room; for (int i = 0; i < 12; ++i) { p.open((web.empty() ? dir : web) + "/h264.mkv", {}, i % 3 * 3.); std::this_thread::sleep_for(std::chrono::milliseconds(i * 13)); if (i % 2) p.close(); } check(true, "opened and closed at any time"); }
    if (chip) {                                        // (last: it is given up for good)
        { Player p; p.room = &room; setenv("VEYAMUX_CHIP_HANG", "15", 1); p.open(dir + "/h264.mkv", {}, 0); until(p, Player::State::Playing, 5); Run r{ p }; r.go(1, false); const auto from = std::chrono::steady_clock::now(); p.close(); check(std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < 4 && ChipDecoder::given(), "a chip that never answers is left behind");
          p.open(dir + "/h264.mkv", {}, 0); check(until(p, Player::State::Playing, 5) && !p.info().chip, "and not asked again"); r.rate = p.info().rate; r.worst = 0; r.next = std::chrono::steady_clock::now(); r.go(1.5); check(r.worst < .02 && p.position() > 1, "FFmpeg plays the next film", p.position()); }
    }
    std::printf("%s\n", wrong ? "FAILED" : "all right"); std::fflush(stdout); if (chip) _exit(wrong != 0);
    return wrong != 0;
}

static void chipTest(const std::string &dir, Room &room) {
    using namespace vey::stream; const std::vector<uint8_t> pps1{ 0, 0, 0, 1, 0x44, 1, 0xc1, 0x11 }, pps2{ 0, 0, 0, 1, 0x44, 1, 0xc1, 0x22 }, other{ 0, 0, 1, 0x44, 1, 0x41, 0x33 }, slice{ 0, 0, 1, 0x26, 1, 7, 7 }, dolby{ 0, 0, 0, 1, 0x7c, 1, 9, 9 };
    std::vector<uint8_t> au, want, got; for (const auto *x : { &pps1, &other, &pps2, &slice, &dolby }) au.insert(au.end(), x->begin(), x->end());
    for (const auto *x : { &other, &pps2, &slice }) want.insert(want.end(), x->begin(), x->end());
    hevcClean(au.data(), au.size(), got); check(got == want && hevcKind(got.data(), got.size()) == 19, "the last of two parameter sets, and no Dolby Vision layer"); hevcClean(got.data(), 2, got); check(got.size() == 2, "too short to be anything");
    { Player p; p.room = &room; setenv("VEYAMUX_CHIP_FAIL", "60", 1); p.open(dir + "/h264.mkv", {}, 0); check(until(p, Player::State::Playing, 5) && p.info().chip, "a chip that gives up in the middle"); Run r{ p }; r.rate = p.info().rate; r.go(2.2, false); r.go(3); unsetenv("VEYAMUX_CHIP_FAIL");
      check(!p.info().chip && p.state() == Player::State::Playing && p.position() > 4 && r.worst < .02, "FFmpeg goes on from there", p.position()); check(std::fabs(r.beep - 2) < .06 || r.beep > 4, "with the sound", r.beep); }
    { Player p; p.room = &room; setenv("VEYAMUX_CHIP_FAIL", "1", 1); p.open(dir + "/hevc10.mkv", {}, 5); check(until(p, Player::State::Playing, 5), "a chip that takes nothing"); Run r{ p }; r.rate = p.info().rate; r.go(1.5, false); r.go(1); unsetenv("VEYAMUX_CHIP_FAIL"); check(!p.info().chip && p.position() > 6 && r.worst < .02, "FFmpeg plays it from where it was asked", r.worst); }
}
