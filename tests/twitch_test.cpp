// twitch_test ADDRESS CHAT FOLDER LOG: Twitch against a made-up one (tests/twitch/server.py): the lists, who is followed, the chat, and broadcasts that
// really play while advertisements are sewn into them. The log tells whether a part that was an advertisement was ever as much as asked for.
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sys/stat.h>
#include <iterator>
#include <sys/stat.h>
#include "../app/media/player.h"
#include "../app/twitch/twitch.h"
using namespace vey;
namespace vey { void logLine(const char *f, ...) { va_list a; va_start(a, f); std::vprintf(f, a); va_end(a); std::puts(""); } }
static int bad;
static void check(bool ok, const char *w, double x = 0) { std::printf("%s %s (%.3f)\n", ok ? "ok  " : "FAIL", w, x); std::fflush(stdout); bad += !ok; }
static void rest(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static std::string text(const std::string &file) { std::ifstream f(file); return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; }
static int count(const std::string &t, const std::string &what) { int n = 0; for (size_t p = 0; (p = t.find(what, p)) != std::string::npos; p += what.size()) ++n; return n; }
struct See { Twitch &t; Site::View v; int seen = 0; const Site::View &operator()() { for (int i = 0; i < 400; ++i) { t.view(v, seen); if (!v.busy) break; rest(20); } return v; } };
static TubeItem live(const char *who) { TubeItem i; i.id = i.channelId = who; i.title = i.channel = who; i.live = true; i.list = "live"; return i; }
struct Run {                                           // what the page does: plays, and opens anew when the broadcast says so
    Twitch &t; Player p; int pictures = 0, heard = 0, opened = 0, frames = 0; int64_t last = 0; double dry = 0; bool ended = false; int height = 0;
    bool start(const TubeItem &i, double from = -1) { t.play(i, from); for (int k = 0; k < 600 && t.state() == Site::State::Looking; ++k) rest(10); if (t.state() != Site::State::Ready) return false; p.open(t.reel()); ++opened; return true; }
    void go(double seconds) {
        auto next = std::chrono::steady_clock::now(); for (int i = 0; i < int(seconds * 60); ++i) {
            Player::Moment m; if (p.moment(1. / 60, m)) { if (m.number != last) { last = m.number; ++pictures; } } if (p.waiting() || p.state() != Player::State::Playing) dry += 1. / 60; else height = p.info().height;
            int16_t s[2 * 800] = {}; p.audio(s, 800); for (const int16_t x : s) if (std::abs(x) > 500) { ++heard; break; }
            if (p.state() == Player::State::Ended) { p.close(); if (t.goesOn()) { p.open(t.reel()); ++opened; last = 0; } else { ended = true; return; } }
            next += std::chrono::microseconds(16667); std::this_thread::sleep_until(next);
        }
    }
    void leave() { t.stop(); p.close(); }
};
int main(int, char **v) {
    setenv("VEYAMUX_TWITCH", v[1], 1); setenv("VEYAMUX_TWITCH_CHAT", v[2], 1); const std::string dir = v[3], log = v[4]; net::start("");
    check(TwitchLive::when("1970-01-02T00:00:01.500Z") == 86401.5 && TwitchLive::when("2026-12-29T20:00:00+01:00") == TwitchLive::when("2026-12-29T19:00:00Z") && std::fabs(TwitchLive::when("2026-12-29T19:00:00Z") - 1798570800) < .01 && TwitchLive::when("no") < 0, "the time of day");
    { const std::string head = "#EXTM3U\n#EXT-X-TARGETDURATION:6\n#EXT-X-PROGRAM-DATE-TIME:2026-12-29T19:00:00Z\n";
      const auto a = TwitchLive::understand(head + "#EXTINF:2.0,live\n1.ts\n#EXTINF:2.0,Amazon|1\n2.ts\n#EXT-X-TWITCH-PREFETCH:3.ts\n", "https://h/p/l.m3u8"), b = TwitchLive::understand(head + "#EXT-X-DATERANGE:ID=\"stitched-ad-1\",CLASS=\"twitch-stitched-ad\",START-DATE=\"2026-12-29T19:00:02Z\",DURATION=2\n#EXTINF:2.0,live\n1.ts\n#EXTINF:2.0,live\n2.ts\n#EXTINF:2.0,live\n3.ts\n", "https://h/"),
                 c = TwitchLive::understand(head + "#EXT-X-DATERANGE:ID=\"stitched-ad-1\"\n#EXTINF:2.0,\n1.ts\n", "https://h/"), d = TwitchLive::understand(head + "#EXTINF:2.0,\r\n1.ts\r\n", "https://h/");
      check(a.parts.size() == 2 && !a.parts[0].ad && a.parts[1].ad && !a.clean() && a.parts[0].url == "https://h/p/1.ts", "what is not called live is an advertisement, and what is only announced is not taken");
      check(b.parts.size() == 3 && !b.parts[0].ad && b.parts[1].ad && !b.parts[2].ad, "so is what lies in the time of one, whatever it is called"); check(c.parts[0].ad && !d.parts[0].ad, "without a name: only when nothing speaks of advertisements");
      const auto e = TwitchLive::understand(head + "#EXT-X-DATERANGE:ID=\"stitched-ad-1\",START-DATE=\"2026-12-29T19:00:02Z\",DURATION=20\n#EXT-X-DATERANGE:ID=\"s\",CLASS=\"twitch-stream-source\",START-DATE=\"2026-12-29T19:00:02Z\",X-TV-TWITCH-STREAM-SOURCE=\"FT|1\"\n#EXT-X-DATERANGE:ID=\"t\",CLASS=\"twitch-stream-source\",START-DATE=\"2026-12-29T19:00:04Z\",X-TV-TWITCH-STREAM-SOURCE=\"live\"\n#EXTINF:2.0,live\n1.ts\n#EXTINF:2.0,live\n2.ts\n#EXTINF:2.0,live\n3.ts\n", "https://h/");
      check(!e.parts[0].ad && e.parts[1].ad && !e.parts[2].ad, "Twitch's own word for where the broadcast goes on"); const auto g = TwitchLive::understand("#EXTM3U\n#EXT-X-TWITCH-ELAPSED-SECS:20.000\n#EXT-X-PROGRAM-DATE-TIME:2026-12-29T19:00:00Z\n#EXTINF:2.0,live\n1.ts\n", ""), i = TwitchLive::understand("#EXTM3U\n#EXT-X-TWITCH-ELAPSED-SECS:0.000\n#EXTINF:10.0,\n0.ts\n#EXTINF:10.0,\n1.ts\n#EXTINF:10.0,\n2.ts\n", "", g.zero); check(!i.dated && std::fabs(i.parts[2].at - g.parts[0].at) < .01, "a recording that only counts from its beginning"); }
    { std::deque<Said> all; std::string answer; check(!twitch::heard("PING :x", all, answer) && answer == "PONG :x\r\n", "the chat's sign of life"); for (const char *broken : { "", "@", "@a", ":", ":x", "@a=b :x", "PRIVMSG", "@a=b :x!x PRIVMSG #a :", "@color=#12 :x PRIVMSG #a :\xf0\x9f", ":x PRIVMSG #a :\xc3" }) twitch::heard(broken, all, answer); check(all.empty(), "broken lines"); }

    Twitch t; See see{ t }; t.wants(1080, false, true, 1); t.open(dir + "/twitch"); see();
    check(see.v.rows.size() == 1 && see.v.rows[0].items.size() == 2 && see.v.rows[0].items[0].id == "clean" && see.v.rows[0].items[0].detail == "Chess · 46K" && see.v.rows[0].items[0].channel == "Clean", "what is live now");
    t.want(see.v.rows[0].items[0]); for (int i = 0; i < 100 && see().rows[0].items[0].pictureFile.empty(); ++i) rest(20); check(!see.v.rows[0].items[0].pictureFile.empty(), "its picture");
    t.more(0); for (int i = 0; i < 100 && see().rows[0].items.size() < 3; ++i) rest(20); check(see.v.rows[0].items.size() == 3 && see.v.rows[0].items[2].id == "third", "and more of them, none twice", double(see.v.rows[0].items.size()));
    t.wants(1080, true, true, 1); t.again(); check(see().rows[0].items[0].id == "dansk", "only in one's own language"); t.wants(1080, false, true, 1);
    t.go(Twitch::Categories); see(); check(see.v.rows.size() == 1 && see.v.rows[0].items[0].upright && see.v.rows[0].items[0].detail == "1.5M", "the categories"); t.enter(see.v.rows[0].items[0]); see(); check(see.v.title == "Chess" && see.v.rows[0].items[0].id == "clean", "what is live in one"); check(t.back() && see().rows[0].items[0].upright && !t.back(), "and back");
    t.go(Twitch::Search, "a \"b\""); see(); check(see.v.rows.size() == 3 && see.v.rows[0].items[0].live && see.v.rows[1].items[0].id == "quiet" && see.v.rows[2].items[0].kind == TubeItem::List, "a search");
    t.go(Twitch::Followed); check(see().message == &tr::twitchNone, "nobody is followed yet"); t.line(live("quiet")); t.line(live("clean")); t.line(live("gone")); check(t.inLine(live("gone")), "followed"); t.line(live("gone")); check(!t.inLine(live("gone")), "and no longer");
    { Twitch other; See two{ other }; other.open(dir + "/twitch"); two(); other.go(Twitch::Followed); two(); check(two.v.rows.size() == 2 && two.v.rows[0].items[0].id == "clean" && two.v.rows[1].items[0].id == "quiet" && two.v.rows[1].items[0].kind == TubeItem::Channel, "it is remembered: who is live comes first"); }
    TubeItem who; who.kind = TubeItem::Channel; who.id = "clean"; who.title = "Clean"; t.enter(who); see(); check(see.v.rows.size() == 3 && see.v.rows[0].items[0].live && see.v.rows[1].items[0].badge == "0:12" && see.v.rows[1].items[0].picture.find("previews-ttv") != std::string::npos && see.v.rows[2].items[0].list == "clip", "a channel"); const TubeItem video = see.v.rows[1].items[0], clip = see.v.rows[2].items[0];
    who.id = "nobody"; t.enter(who); check(see().message == &tr::twitchOffline, "a channel that is not there");

    // signing in: a code to type or scan, who the account follows, a key that is renewed, and out again
    { check(t.canSignIn(), "VeyAmux has its own number at Twitch"); }
    { std::ofstream(dir + "/twitch/client.txt") << "testclient0123\r\n"; setenv("VEYAMUX_TWITCH_ID", v[1], 1); setenv("VEYAMUX_TWITCH_API", v[1], 1); const std::string file = dir + "/twitch/account.json"; struct stat st{};
      Twitch a; See in{ a }; a.open(dir + "/twitch"); in(); check(a.canSignIn() && !in.v.signedIn, "another number can be put there"); a.signIn(); for (int i = 0; i < 200 && in().code.empty(); ++i) rest(20);
      check(in.v.code == "ABCDEFGH" && in.v.address == "twitch.tv/activate" && in.v.link == "https://www.twitch.tv/activate?device-code=ABCDEFGH" && !in.v.busy, "the code, the page and the link for the camera"); a.go(Twitch::LiveNow); in(); rest(1300); check(in().code.empty() && !in.v.signedIn, "one can think better of it");
      a.signIn(); for (int i = 0; i < 500 && !(in().signedIn && !in.v.busy && !in.v.rows.empty()); ++i) rest(20); check(in.v.signedIn && in.v.code.empty() && in.v.rows.size() == 2, "signed in");
      std::string who; for (const TubeRow &r : in.v.rows) for (const TubeItem &i : r.items) who += i.id + " "; check(who == "clean other more0 more119 quiet ", who.c_str()); check(stat(file.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600 && text(file).find("access") == std::string::npos, "the key lies where only VeyAmux reads it");
      TubeItem o; o.kind = TubeItem::Channel; o.id = o.channelId = "other"; check(a.inLine(o), "followed there is followed here"); a.line(o); check(!a.inLine(o), "and can be left out here"); a.again(); in(); who.clear(); for (const TubeRow &r : in.v.rows) for (const TubeItem &i : r.items) who += i.id + " "; check(who.find("other") == std::string::npos, "it is gone"); a.line(o); check(a.inLine(o), "and back");
      net::Request q; q.url = std::string(v[1]) + "/expire"; net::fetch(q); a.again(); in(); check(in.v.signedIn && in.v.rows.size() == 2, "a key that ran out is renewed");
      { Twitch b; See two{ b }; b.open(dir + "/twitch"); b.go(Twitch::Followed); two(); check(two.v.signedIn && two.v.rows.size() == 2 && two.v.rows[0].items.size() >= 2, "the next start knows the account"); }
      a.go(Twitch::LiveNow); in(); a.again(); net::fetch(q); a.go(Twitch::Followed); in(); a.again(); in(); check(!in.v.signedIn && in.v.rows.size() == 2, "when Twitch no longer knows the key: signed out, and what is followed here stays"); check(stat(file.c_str(), &st) != 0, "the key is gone");
      a.signIn(); for (int i = 0; i < 500 && !(in().signedIn && !in.v.busy && !in.v.rows.empty()); ++i) rest(20); a.signOut(); for (int i = 0; i < 100 && in().signedIn; ++i) rest(20); rest(300); check(!in().signedIn && stat(file.c_str(), &st) != 0 && text(log).find("KEY /oauth2/revoke") != std::string::npos, "signed out"); check(text(log).find("secretdevice") == std::string::npos, "no key in any address"); }

    for (const auto &[id, what] : { std::pair{ "off", &tr::twitchOffline }, std::pair{ "nobody", &tr::twitchOffline }, std::pair{ "far", &tr::twitchRegion }, std::pair{ "paid", &tr::twitchSubs } }) { Run r{ t }; std::string more; check(!r.start(live(id)) && t.why(more) == what, id); r.leave(); }
    { Run r{ t }; check(r.start(live("clean")), "a broadcast"); r.go(12); check(r.pictures > 280 && r.opened == 1 && r.heard > 400 && r.height == 360, "plays, with its sound", r.pictures);
      std::deque<Said> said; int seen = 0; t.chat(said, seen); check(said.size() == 2 && said[0].name == "Anna" && said[0].text.find("hej, søde") == 0 && said[0].text.find("venner") != std::string::npos && said[0].color != 0x0000ff && said[1].text == "vinker", "its chat, without what was taken back", double(said.size())); check(text(log).find("PONG") != std::string::npos, "and it answers there"); r.leave(); }
    { Run r{ t }; check(r.start(live("preroll")), "one that begins with advertisements"); r.go(7); check(r.pictures > 120 && t.spared() == 1 && r.opened == 1, "it begins at once, without them", r.pictures); r.leave(); }
    { Run r{ t }; r.start(live("midroll")); r.go(30); check(r.pictures > 820 && r.opened == 1 && t.spared() == 1 && r.dry < 2, "advertisements in the middle: nobody notices", r.pictures); check(r.heard > 1500, "nor in the sound", r.heard); r.leave(); }
    for (const char *who : { "taped", "dateless" }) { Run r{ t }; r.start(live(who)); r.go(who[0] == 't' ? 48 : 24); check(r.opened == 1 && t.spared() == 1 && r.dry < 2, "every list has them: the recording of it goes on, and nobody notices", r.dry); check(r.pictures > (who[0] == 't' ? 1370 : 640) && r.heard > (who[0] == 't' ? 2700 : 1250), who, r.pictures); r.leave(); }
    { Run r{ t }; r.start(live("everywhere")); r.go(4); check(r.pictures == 0 && t.waits(), "advertisements in every list: it waits, and shows none"); r.go(12); check(r.pictures > 100 && !t.waits() && !r.ended, "and begins when they are over", r.pictures); r.leave(); }
    { Run r{ t }; r.start(live("smaller")); r.go(4); check(r.height == 360, "one that is only to be had small"); r.go(14); check(r.height == 180 && r.opened == 2 && t.spared() == 1, "goes on small", r.height); r.go(32); check(r.height == 360 && r.opened == 3 && !r.ended, "and comes back", r.height); check(r.pictures > 1050, "with next to nothing lost", r.pictures); r.leave(); }
    { Run r{ t }; check(r.start(video), "a past broadcast"); r.go(3); check(std::fabs(r.p.duration() - 12) < .1 && r.pictures > 60, "plays", r.p.duration()); r.p.seek(6.5); r.go(2); check(r.p.position() > 6.5 && r.p.position() < 10, "and can be gone through", r.p.position()); t.progress(11, 40); r.leave(); const std::string l = text(log); check(l.find("PAST 2-muted.ts") != std::string::npos && l.find("unmuted") == std::string::npos && l.find("PAST ad.ts") == std::string::npos, "a muted part is found, an advertisement in it is not"); }
    { Run r{ t }; check(r.start(video) && r.p.state() != Player::State::Failed && t.reel().start == 11, "and is taken up again", t.reel().start); r.leave(); }
    { Run r{ t }; TubeItem sewn = video; sewn.id = "778"; check(r.start(sewn), "a past broadcast with advertisements sewn into it"); r.go(3); check(r.pictures > 60, "its plain files play", r.pictures); r.leave(); }
    { Run r{ t }; check(r.start(clip), "a clip"); r.go(2); check(r.pictures > 40, "plays", r.pictures); r.leave(); }
    { Run r{ t }; r.start(live("everywhere")); r.go(1); const auto from = std::chrono::steady_clock::now(); r.leave(); check(std::chrono::steady_clock::now() - from < std::chrono::seconds(1), "leaving while it waits is quick"); }
    const std::string l = text(log); check(count(l, "AD\n") == 0, "not one advertisement was ever fetched", count(l, "AD\n")); check(count(l, "VISIT") < 80, "and Twitch was not asked more than needed", count(l, "VISIT"));
    std::printf("%s\n", bad ? "FAILED" : "all right"); return bad != 0;
}
