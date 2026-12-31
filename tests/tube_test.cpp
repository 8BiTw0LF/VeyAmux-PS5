// tube_test ADDRESS FOLDER LOG: YouTube against a made-up one (tests/tube/server.py): the feeds, what is left out, the sign-in, and videos that
// really play, from whole files, in pieces and as a broadcast. VEYAMUX_TUBE is set to ADDRESS here.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include "../app/media/hls.h"
#include "../app/media/player.h"
#include "../app/tube/tube.h"
using namespace vey;
namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::vprintf(f, a); va_end(a); std::puts(""); } }
static int bad;
static void check(bool ok, const char *w, double x = 0) { std::printf("%s %s (%.3f)\n", ok ? "ok  " : "FAIL", w, x); std::fflush(stdout); bad += !ok; }
static void rest(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
struct Room : ChipRoom {                               // as the graphics memory: the same pieces for every film
    std::vector<std::vector<uint8_t>> b; bool make(size_t bytes, int count, uint8_t **at) override { if (b.size() < size_t(count) || b[0].size() < bytes + 0x4000) b.assign(size_t(count), std::vector<uint8_t>(bytes + 0x4000)); for (int i = 0; i < count; ++i) at[i] = reinterpret_cast<uint8_t *>((reinterpret_cast<uintptr_t>(b[size_t(i)].data()) + 0x3fff) & ~uintptr_t(0x3fff)); return true; }
};
struct See { YouTube &t; YouTube::View v; int seen = 0; const YouTube::View &operator()() { for (int i = 0; i < 400; ++i) { t.view(v, seen); if (!v.busy) break; rest(20); } return v; } };
static std::string text(const std::string &file) { std::ifstream f(file); return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; }
struct Run { Player &p; double worst = 0; int pictures = 0, heard = 0; int64_t last = 0; bool backwards = false;
    bool go(double seconds) { auto next = std::chrono::steady_clock::now(); for (int i = 0; i < int(seconds * 60); ++i) { Player::Moment m; const double before = p.position(); if (p.moment(1. / 60, m)) { if (m.number != last) { backwards |= m.number < last; last = m.number; ++pictures; } } int16_t s[2 * 800] = {}; p.audio(s, 800); for (const int16_t x : s) if (std::abs(x) > 500) { ++heard; break; } worst = std::max(worst, std::fabs(p.position() - before)); next += std::chrono::microseconds(16667); std::this_thread::sleep_until(next); } return p.state() == Player::State::Playing; } };
static bool playing(YouTube &t, Player &p, const TubeItem &i, double from) { t.play(i, from); for (int k = 0; k < 600 && t.state() == YouTube::State::Looking; ++k) rest(10); if (t.state() != YouTube::State::Ready) return false; p.open(t.reel()); for (int k = 0; k < 900 && p.state() == Player::State::Opening; ++k) rest(10); return p.state() == Player::State::Playing; }
static TubeItem video(const char *id, int seen = 0) { TubeItem i; i.id = id; i.title = id; i.seen = seen; return i; }
int main(int, char **v) {
    setenv("VEYAMUX_TUBE", v[1], 1); const std::string dir = v[2], log = v[3]; net::start(""); YouTube::Wish wish;
    { // sound at another speed: as long as it should be, and the same pitch
      Stretch s; const int n = 96000; std::vector<int16_t> in(2 * n), out; for (int i = 0; i < n; ++i) in[2 * i] = in[2 * i + 1] = int16_t(8000 * std::sin(i * 2 * M_PI * 440 / 48000));
      for (const double speed : { 1.5, .5 }) { s.clear(); out.clear(); size_t at = 0; for (;;) { int16_t b[2 * 256]; size_t made = 0; at += s.pull(in.data() + 2 * at, n - at, 2, speed, b, 256, made); if (!made) break; out.insert(out.end(), b, b + 2 * made); }
          int turns = 0; double jump = 0; for (size_t i = 2; i < out.size(); i += 2) { turns += out[i] >= 0 && out[i - 2] < 0; jump = std::max(jump, std::fabs(double(out[i]) - out[i - 2])); } const double length = double(out.size()) / 2 / 48000, pitch = turns / length;
          check(std::fabs(length - 2 / speed) < .12 && std::fabs(pitch - 440) < 6 && jump < 900, "another speed, the same pitch, no clicks", pitch); } }
    { const auto c = Hls::choices("#EXTM3U\n#EXT-X-MEDIA:TYPE=AUDIO,GROUP-ID=\"a\",URI=\"a.m3u8\"\n#EXT-X-STREAM-INF:RESOLUTION=1920x1080,FRAME-RATE=60,AUDIO=\"a\"\n/x/y.m3u8\n#EXT-X-STREAM-INF:RESOLUTION=3840x2160\nz.m3u8\n", "https://h/p/m.m3u8?q=/", 1080);
      check(c.size() == 2 && c[0].url == "https://h/x/y.m3u8" && c[0].sound == "https://h/p/a.m3u8" && c[1].height == 2160, "a broadcast's choices"); }
    for (const char *broken : { "", "{", "[]", "null", "{\"playabilityStatus\":5,\"streamingData\":{\"adaptiveFormats\":[1,{\"mimeType\":2}]}}", "[{\"videoID\":\"x\",\"segments\":[1,{\"segment\":[1]}]}]" }) { tube::read(broken); tube::understand(broken); tube::skips(broken, "x"); tube::titleFrom(broken, "x"); } check(true, "broken answers do no harm");
    {   // an HDR one only on an HDR screen, and never in exchange for fewer lines or pictures
        tube::Answer one; const auto add = [&](int tag, int h, int fps, const char *kind, bool hdr) { tube::Format f; f.tag = tag; f.width = h * 16 / 9; f.height = h; f.fps = fps; f.kind = kind; f.hdr = hdr; f.bits = 1000; one.formats.push_back(f); };
        add(1, 2160, 60, "vp9", false); add(2, 2160, 60, "vp9", true); add(3, 2160, 60, "av1", true); add(4, 1080, 60, "h264", false); add(5, 0, 0, "opus", false); tube::Format p, s;
        check(tube::pick(one, 2160, true, p, s, true) && p.tag == 2 && tube::pick(one, 2160, true, p, s) && p.tag == 1, "HDR on an HDR screen, the ordinary one on another");
        one.formats[1].height = 1440; one.formats[1].width = 2560; check(tube::pick(one, 2160, true, p, s, true) && p.tag == 1, "not HDR with fewer lines");
    }

    YouTube t; See see{ t, {}, 0 }; wish.titles = true; t.wants(wish, 1); t.open(dir + "/youtube"); see();
    check(see.v.rows.size() >= 2 && see.v.rows[0].title == "For you" && see.v.rows[1].items.size() == 2 && see.v.rows[1].items[0].kind == TubeItem::Channel && see.v.rows[1].items[1].kind == TubeItem::List, "nobody is signed in: the topics", double(see.v.rows.size()));
    const auto &first = see.v.rows[0].items; bool ads = false, shorts = false; for (const TubeItem &i : first) { ads |= i.title == "BUY THIS"; shorts |= i.tall; }
    check(!ads && !shorts && first.size() == 9 && first[0].channel == "A channel" && first[0].detail == "1.2M views · 3 days ago" && first[0].badge == "0:24" && first[0].picture.find("/hq.jpg") != std::string::npos && first[0].channelId.size() == 24, "a video's card, without advertisements and Shorts", double(first.size()));
    t.want(first[0]); for (int i = 0; i < 100 && see().rows[0].items[0].title == "A whole file"; ++i) rest(20);
    check(see.v.rows[0].items[0].title == "An iPhone honest title", "DeArrow's title");
    t.go(YouTube::Music); see(); t.more(0); for (int i = 0; i < 100 && see().rows[0].items.size() < 13; ++i) rest(20);
    check(see.v.rows[0].items.size() == 13, "a row goes on", double(see.v.rows[0].items.size())); const size_t rows = see.v.rows.size(); t.more(-1); for (int i = 0; i < 100 && see().rows.size() == rows; ++i) rest(20); check(see.v.rows.size() == rows + 1 && see.v.rows.back().title == "Later", "the page goes on"); t.more(-1); rest(100); check(see().rows.size() == rows + 1, "and ends");
    wish.unseen = true; t.wants(wish, 1); t.again(); see(); check(std::none_of(see.v.rows[0].items.begin(), see.v.rows[0].items.end(), [](const TubeItem &i) { return i.id == "seen0000001"; }), "what was seen is hidden"); wish.unseen = false; t.wants(wish, 1);
    t.enter(see.v.rows[1].items[0]); see(); check(see.v.title == "A channel" && see.v.rows.size() == 2 && see.v.rows[0].name == &tr::tubeNewest && see.v.rows[0].items[0].title == "The newest", "a channel: the newest first"); check(t.back() && see().rows[0].title == "For you" && !t.back(), "and back");
    t.go(YouTube::Search, "søg \"dette\""); see(); check(see.v.rows.size() == 1 && see.v.rows[0].items.size() == 2 && see.v.rows[0].items[0].title.find("dette") != std::string::npos && see.v.rows[0].items[1].live, "a search");
    t.go(YouTube::Subscriptions); check(see().message == &tr::tubeSignIn, "subscriptions want somebody signed in");
    t.line(video("queued00001")); t.line(video("whole000001")); t.line(video("queued00001")); t.go(YouTube::Queue); check(see().rows.size() == 1 && see.v.rows[0].items.size() == 1 && t.inLine(video("whole000001")), "the queue"); t.line(video("whole000001")); t.go(YouTube::Queue); check(see().message == &tr::tubeNoQueue, "an empty queue says so");

    { Player p; check(playing(t, p, video("whole000001"), 0), "a video of whole files plays"); check(p.info().width == 640 && p.info().video == "vp9" && std::fabs(p.duration() - 24) < .1, "the best picture there is", p.info().height);
      Run r{ p }; r.go(2); const double sound = r.heard / 120.; check(p.position() > 1.6 && r.pictures > 45 && !r.backwards && sound > .7 && r.worst < .1, "with its sound, in step", p.position());
      auto w = t.takeSubtitles(); for (int i = 0; i < 100 && w.size() < 2; ++i) { rest(20); for (auto &x : t.takeSubtitles()) w.push_back(x); } check(w.size() == 2 && w[0].first == "English → da", "subtitles, and made into the viewer's language", double(w.size())); if (!w.empty()) p.addSubtitle(w[0].first, w[0].second);
      for (int i = 0; i < 200 && t.skips().size() < 3; ++i) rest(10);
      const auto s = t.skips(); check(s.size() == 3 && s[0].from == 6 && s[0].byItself && !s[1].byItself && s[2].kind == "poi_highlight", "SponsorBlock: the sponsor by itself, the intro is offered", double(s.size()));
      p.seek(12); r.go(1.2); check(p.position() > 12.2 && p.position() < 13.6, "to another place", p.position()); p.setSpeed(2); const double a = p.position(); r.heard = 0; r.go(1.5); check(std::fabs(p.position() - a - 3) < .4 && r.heard > 60, "twice as fast, with sound", p.position() - a); p.setSpeed(1);
      TubeItem n; check(t.next(n) && n.id == "pieces00001", "what comes next"); t.line(video("queued00001")); check(t.next(n) && n.id == "queued00001", "the queue comes before it"); t.line(video("queued00001"));
      p.seek(22.5); r.go(3); check(p.state() == Player::State::Ended, "to its end", p.position()); t.progress(11, 24); t.stop(); }
    t.go(YouTube::History); check(see().rows.size() == 1 && see.v.rows[0].items[0].id == "whole000001" && see.v.rows[0].items[0].seen > 30, "it is in the history of this console", see.v.rows.empty() ? 0 : see.v.rows[0].items[0].seen);
    { Player p; check(playing(t, p, video("whole000001"), -1), "again"); check(std::fabs(p.position() - 11) < 1.2, "from where it was left", p.position()); p.close(); }
    for (const char *id : { "pieces00001", "pieces00002" }) {
        Player p; check(playing(t, p, video(id), 0), "a video in pieces plays"); Run r{ p }; r.go(6); check(p.position() > 5.5 && r.pictures > 150 && !r.backwards && r.heard > 300, "over the edges of its pieces", p.position());
        p.seek(17); r.go(1.5); check(p.position() > 17.3 && p.position() < 18.7, "to another place in it", p.position()); p.seek(3); r.go(1.5); check(p.position() > 3.3 && p.position() < 4.7, "and back", p.position()); p.seek(22); r.go(3.5); check(p.state() == Player::State::Ended, "to its end", p.position()); }
    { Player p; check(playing(t, p, video("pieces00001", 50), -1) && std::fabs(p.position() - 12) < 1.5, "in pieces from the middle", p.position()); Run r{ p }; r.go(1); check(p.position() > 12.3 && r.heard > 30, "goes on there", p.position()); }
    { Player p; std::string more; const bool ok = playing(t, p, video("proof000001"), 0); check(!ok, "a server that wants proof of its own app: an error"); check(t.state() == YouTube::State::Failed && t.why(more) == &tr::tubeRefused, "with a reason"); }
    Room room;
    { Player p; p.room = &room; check(playing(t, p, video("live0000001"), 0), "a broadcast plays"); Run r{ p }; r.go(9); check(r.pictures > 200 && p.duration() == 0 && r.heard > 400 && !r.backwards, "and goes on", r.pictures); p.close(); }
    for (const char *id : { "live0000002", "live0000003" }) { Player p; p.room = &room; check(playing(t, p, video(id), 0), "a broadcast whose sound lies apart plays"); Run r{ p }; r.go(6); check(r.pictures > 130 && r.heard > 280 && !r.backwards, "and goes on, with its sound", r.pictures); p.close(); }
    { Player p; check(playing(t, p, video("narrow00001"), 0), "a server that only gives small pieces"); Run r{ p }; r.go(2); p.seek(15); r.go(1.5); check(p.position() > 15.3 && p.position() < 16.7 && !p.refused(), "gives them all", p.position()); }
    { Player p; const bool ok = playing(t, p, video("half0000001"), 0); p.seek(20); for (int i = 0; i < 300 && p.state() != Player::State::Failed; ++i) { Player::Moment m; p.moment(1. / 60, m); rest(10); } check(ok && p.state() == Player::State::Failed && p.refused(), "a file that stops half way is no ending");
      t.refused(); p.close(); check(playing(t, p, video("half0000001"), 20), "and comes another way"); Run r{ p }; r.go(1); check(p.position() > 20.3 && p.position() < 21.7, "from there", p.position()); }
    { Player p; p.room = &room; const bool ok = playing(t, p, video("soon0000001"), 0); check(ok && p.info().height == 360, "one that comes for some seconds only, finer than in parts", p.info().height); Run r{ p }; r.go(5); check(p.position() > 4.5 && !r.backwards, "plays", p.position());
      for (int i = 0; i < 3000 && p.state() != Player::State::Failed; ++i) { Player::Moment m; p.moment(1. / 60, m); int16_t b[512]; p.audio(b, 256); rest(5); } check(p.state() == Player::State::Failed && p.refused(), "until it does not come", p.position()); }
    for (const char *id : { "parts000001", "parts000002" }) {
        Player p; p.room = &room; check(playing(t, p, video(id), 0) && std::fabs(p.duration() - 24) < .5, "one that is refused in every other way comes in parts", p.duration()); Run r{ p }; r.go(4); check(p.position() > 3.5 && r.pictures > 90 && r.heard > 180 && !r.backwards, "and plays", p.position());
        p.seek(15); r.go(1.5); check(p.position() > 15.3 && p.position() < 16.7, "to another place in it", p.position()); r.heard = 0; r.go(1); check(r.heard > 40, "with its sound", r.heard); p.seek(22.5); r.go(3.5); check(p.state() == Player::State::Ended, "to its end", p.position()); }
    for (int i = 0; i < 10; ++i) { Player p; t.play(video(i & 1 ? "pieces00001" : "whole000001"), i); rest(i * 23); if (t.state() == YouTube::State::Ready) p.open(t.reel()); rest(i * 11); if (i % 3 == 0) t.stop(); } check(true, "opened and left at any time");
    std::string more; const auto fails = [&](const char *id) { t.play(video(id), 0); for (int k = 0; k < 600 && t.state() == YouTube::State::Looking; ++k) rest(10); return t.state() == YouTube::State::Failed ? t.why(more) : nullptr; };
    check(fails("adults00001") == &tr::tubeSignInVideo && more == "Sign in to confirm your age", "one that asks for the viewer's age"); check(fails("gone0000001") == &tr::tubeCannot && more == "Video unavailable", "one that is gone"); check(fails("later000001") == &tr::tubeSoon, "one that has not begun");

    t.signIn(); for (int i = 0; i < 200 && see().code.empty(); ++i) rest(20); check(see.v.code == "ABC-DEF-GHI" && see.v.address == "www.youtube.com/activate", "the code to sign in with"); for (int i = 0; i < 400 && !see().signedIn; ++i) rest(20); see();
    check(see.v.signedIn && !see.v.rows.empty() && see.v.rows[0].title == "For you", "signed in"); struct stat st{}; check(stat((dir + "/youtube/account.json").c_str(), &st) == 0 && (st.st_mode & 0777) == 0600, "the key is for VeyAmux only");
    t.go(YouTube::Subscriptions); check(see().rows.size() == 1 && see.v.rows[0].items[0].title == "From a subscription", "its subscriptions");
    { Player p; check(playing(t, p, video("whole000001"), 0), "a video, signed in"); Run r{ p }; for (int i = 0; i < 40; ++i) { r.go(.1); t.progress(p.position(), 24); } t.like(1); t.subscribe(true); check(t.liked() == 1 && t.subscribed(), "liked, and subscribed to"); t.progress(23, 24); t.stop(); rest(600); }
    { Player p; const bool ok = playing(t, p, video("member00001"), 6); check(ok && text(log).find("refused") != std::string::npos, "a video that is refused to the one signed in comes another way"); if (ok) { Run r{ p }; r.go(1); check(p.position() > 6.5 && p.position() < 8, "from where it was asked", p.position()); } p.close(); const size_t n = text(log).size(); check(playing(t, p, video("member00001"), 0) && text(log).find("refused", n) == std::string::npos, "and the closed way is not tried again at once"); t.stop(); }
    { YouTube again; See look{ again, {}, 0 }; again.wants(wish, 0); again.open(dir + "/youtube"); check(look().signedIn && !look.v.rows.empty(), "still signed in after a restart"); again.signOut(); check(!look().signedIn, "signed out"); }
    const std::string all = text(log); const auto has = [&](const char *x) { return all.find(x) != std::string::npos; };
    check(has("stats playback whole000001") && has("stats watchtime whole000001 23.000 Bearer ACCESS2"), "YouTube's history is told"); check(has("like/like TVHTML5") && has("subscription/subscribe"), "and the thumb"); check(!has("BAD"), "the key goes to the TV app's requests only"); check(has("player TVHTML5 7.20261220.10.00 whole000001") && has("file v.webm bytes=0-524287 Mozilla/5.0 (Macintosh"), "as the app it was given to, a part at a time");
    check(text(dir + "/youtube/account.json").find("REFRESH") == std::string::npos, "nothing of the account is left");
    std::puts(bad ? "NOT all right" : "all right"); return bad != 0;
}
