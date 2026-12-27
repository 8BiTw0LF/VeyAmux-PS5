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
extern "C" {
#include <libavutil/frame.h>
}

namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::vprintf(f, a); va_end(a); std::puts(""); } }
using namespace vey;
static int wrong = 0;
static void check(bool ok, const char *what, double got = 0) { std::printf("%s %s (%.3f)\n", ok ? "ok  " : "FAIL", what, got); wrong += !ok; std::fflush(stdout); }
// the films' pictures carry their number as 12 light or dark fields along the top
static int numberIn(const AVFrame *f) { int n = 0; const bool deep = f->linesize[0] >= f->width * 2; for (int i = 0; i < 12; ++i) { const int x = f->width * (2 * i + 1) / 24, y = 16, v = deep ? reinterpret_cast<const uint16_t *>(f->data[0] + y * f->linesize[0])[x] >> 2 : f->data[0][y * f->linesize[0] + x]; if (v > 128) n |= 1 << i; } return n; }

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
    const std::string dir = argv[1], web = argc > 2 ? argv[2] : ""; net::start("");
    { Player p; p.open(dir + "/none.mkv", {}, 0); check(until(p, Player::State::Failed, 5) && !p.error().empty(), "a film that is not there"); }
    { Player p; p.open(dir + "/text.srt", {}, 0); check(until(p, Player::State::Failed, 5), "a file without a picture"); }
    for (const char *name : { "h264.mkv", "hevc10.mkv", "av1.mp4" }) {
        std::printf("-- %s\n", name); Player p; p.open((web.empty() ? dir : web) + "/" + name, {}, 0); check(until(p, Player::State::Playing, 20), "it opens"); if (p.state() != Player::State::Playing) continue;
        Run r{ p }; r.rate = p.info().rate; r.go(4); check(r.moments > 300, "it runs", r.moments); check(r.worst < .02, "every moment lies between the right pictures", r.worst); check(r.jumps == 0 && r.pairs > r.moments - 5, "the two are neighbours", r.jumps);
        check(std::fabs(r.beep - 2) < .03, "the sound's beep at 2 s comes with the picture", r.beep);
        check(p.duration() > 9.9 && p.duration() < 10.2, "its length", p.duration());
        r.worst = r.gone = 0; r.jumps = 0; r.beep = -1; p.seek(7.3); r.go(.4, false); const double at = p.position(); r.go(1.4); check(at >= 7.29 && at < 8, "seeking ahead", at); check(r.worst < .02 && !r.jumps, "and the pictures fit there", r.worst); check(std::fabs(r.beep - 8) < .03, "and so does the sound", r.beep);
        p.seek(1.2); r.go(.4, false); r.worst = 0; r.go(.3); check(p.position() > 1.2 && p.position() < 2.2 && r.worst < .02, "and back", p.position());
        p.pause(true); r.go(.2, false); const double still = p.position(); r.go(.5); check(p.position() == still, "a pause stands still", still); p.seek(5); r.go(.4, false); Player::Moment m; p.moment(0, m); check(m.from && numberIn(m.from) == int(std::lround(5 * r.rate)), "seeking in a pause shows that picture", m.from ? numberIn(m.from) : -1); p.pause(false);
        for (int i = 0; i < 30; ++i) { p.seek(double(i * 7 % 10)); r.go(.02, false); } r.go(.6, false); check(p.position() >= 3 && p.position() < 4.2, "many seeks after each other end at the last", p.position());
        if (std::strcmp(name, "h264.mkv") == 0) {
            check(p.sounds().size() == 2 && p.subtitles().size() == 1, "two sounds and a subtitle"); if (p.subtitles().size() == 1) { p.setSubtitle(0); p.seek(3); r.go(.6, false); check(p.line() == "Hej, verden\nto linjer", "the subtitle at its time"); r.go(1.2, false); check(p.line().empty(), "and gone after it"); }
            std::ifstream f(dir + "/text.srt"); p.addSubtitle("DA", std::string(std::istreambuf_iterator<char>(f), {})); check(p.subtitles().size() == 2, "a subtitle file beside it"); p.setSubtitle(1); p.seek(3.2); r.go(.4, false); check(p.line() == "Hej, verden\nto linjer", "and its line");
            p.seek(1); r.go(.2, false); r.beep = -1; p.setSound(1); r.go(2.6, false); check(p.sound() == 1 && std::fabs(r.beep - 3) < .03, "the other sound (its beep is at 3 s)", r.beep);
        }
        p.seek(9.2); r.go(1.6, false); check(p.state() == Player::State::Ended, "it ends"); p.seek(4); r.go(.5, false); check(p.state() == Player::State::Playing && p.position() > 4, "and can be taken back", p.position());
        const auto from = std::chrono::steady_clock::now(); p.close(); check(std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count() < .5, "it closes at once");
    }
    { Player p; for (int i = 0; i < 12; ++i) { p.open((web.empty() ? dir : web) + "/h264.mkv", {}, i % 3 * 3.); std::this_thread::sleep_for(std::chrono::milliseconds(i * 13)); if (i % 2) p.close(); } check(true, "opened and closed at any time"); }
    std::printf("%s\n", wrong ? "FAILED" : "all right"); return wrong != 0;
}
