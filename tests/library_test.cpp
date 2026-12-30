// Jellyfin and Plex against the made-up server (tests/media_server.py): library_test ADDRESS FOLDER LOG
#include "../app/media/library.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>

namespace vey { std::string said; std::mutex saying; void logLine(const char *f, ...) { char t[600]; va_list a; va_start(a, f); std::vsnprintf(t, sizeof(t), f, a); va_end(a); std::lock_guard l(saying); said += std::string(t) + "\n"; } }
using namespace vey;
static int wrong = 0;
static void check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); wrong += !ok; std::fflush(stdout); }
template <class F> static bool until(F f, double s = 8) { for (int i = 0; i < int(s * 50); ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(20)); } return false; }
static std::string file(const std::string &p) { std::ifstream f(p); return { std::istreambuf_iterator<char>(f), {} }; }
static bool ready(MediaLibrary &m, size_t least = 1) { return until([&] { const auto v = m.view(); return !v.busy && !v.signIn && v.items.size() >= least; }); }
static int find(MediaLibrary &m, const std::string &name) { const auto v = m.view(); for (size_t i = 0; i < v.items.size(); ++i) if (v.items[i].label(0) == name) return int(i); return -1; }
static bool into(MediaLibrary &m, const std::string &name) { const int i = find(m, name); if (i < 0) return false; m.enter(i); return ready(m); }

int main(int, char **argv) {
    const std::string at = argv[1], folder = argv[2], log = argv[3]; net::start(""); setenv("VEYAMUX_PLEX", at.c_str(), 1); setenv("VEYAMUX_JELLYFIN", "127.0.0.1", 1);
    check(MediaLibrary::address(" 10.0.0.5/ ") == "http://10.0.0.5:8096" && MediaLibrary::address("https://a.b/web/") == "https://a.b" && MediaLibrary::address("a.b:80") == "http://a.b:80", "addresses as people type them");
    { MediaLibrary m; m.open(MediaLibrary::Kind::Jellyfin, folder);
      check(m.view().signIn && until([&] { return m.view().found.size() == 1; }) && m.view().found[0].url == at, "Jellyfin is found on the network");
      m.signIn("127.0.0.1:1"); check(until([&] { return m.view().message == &tr::mediaUnreachable; }), "an address where nobody is"); m.signIn(at);
      check(until([&] { return m.view().code == "482913"; }), "the code to confirm"); check(ready(m, 5) && m.view().path[0] == "Living room", "signed in when it is confirmed");
      check(find(m, "Continue watching") == 0 && find(m, "Films") > 0 && find(m, "Music") < 0 && find(m, "Sign out") > 0, "its libraries");
      check(into(m, "Films") && find(m, "Genres") == 3 && into(m, "Genres") && into(m, "Sea") && m.view().items.size() == 37, "by genre"); check(m.back() && ready(m) && m.back() && ready(m) && into(m, "All") && m.view().items.size() == 40, "all of them");
      const auto films = m.view().items; check(films[1].resume == 6 && films[3].played && films[0].sub == "2010 · 1 h 40 min", "how far, what is seen, how long"); for (int i = 0; i < 40; ++i) m.want(i);
      check(until([&] { int n = 0; for (const auto &x : m.view().items) n += !x.pictureFile.empty() && x.pictureFile[0] == '/'; return n == 40; }), "their pictures");
      MediaSource s; check(m.play(films[1], false, s) && s.start == 6 && s.url == at + "/Videos/m1/stream?static=true" && s.url.find("KEY") == std::string::npos, "a film goes on where it was left");
      check(until([&] { return m.parts().size() == 1; }) && m.parts()[0].intro && m.parts()[0].to == 3, "its intro"); std::vector<std::pair<std::string, std::string>> t; check(until([&] { if (t.empty()) t = m.takeSubtitles(); return t.size() == 1; }) && t[0].first == "dan · Dansk", "its subtitles");
      m.progress(6, 10, false); m.progress(6.5, 10, true); check(until([&] { return file(log).find("jellyfin Progress m1 6") != std::string::npos; }), "a pause is told"); m.progress(9.8, 10, false); m.stop();
      check(until([&] { return file(log).find("jellyfin Stopped m1 10\njellyfin seen m1") != std::string::npos; }), "seen to the end is told");
      while (m.back()) ready(m);
      m.find("nothing"); check(until([&] { return !m.view().busy && m.view().items.empty(); }) && m.view().path.size() == 2, "a search that finds nothing"); m.find("lys & hav"); check(ready(m, 3) && m.view().items.size() == 3 && m.view().path.size() == 2 && m.view().items[2].picture.find("/Items/s1/") == 0 && file(log).find("jellyfin search lys & hav") != std::string::npos, "one that finds a film, a series and an episode"); check(m.back() && ready(m, 5) && find(m, "Films") > 0, "and back from it");
      { check(ready(m) && into(m, "Continue watching") && m.view().items.size() == 2 && !m.view().items[1].wide && m.view().items[1].picture.compare(0, 18, "/Items/s1/Images/P") == 0 && m.view().items[1].picture.find("fillHeight") != std::string::npos, "an episode among films shows its series' poster"); while (m.back()) ready(m); }
      check(ready(m) && into(m, "Series") && into(m, "All") && into(m, "Harbour Lights") && into(m, "Season 1") && m.view().items.size() == 2 && m.view().items[1].sub == "Harbour Lights · S1E2 · 0 min" && m.view().items[1].wide && m.view().items[1].picture.compare(0, 10, "/Items/e2/") == 0, "a series"); MediaItem n;
      check(m.play(m.view().items[0], true, s) && m.next(n) && n.key == "e2", "the next episode in the list"); check(m.play(m.view().items[1], true, s) && until([&] { return m.next(n) && n.key == "e3"; }), "and the one the server knows"); m.progress(2, 10, false); }
    check(file(log).find("jellyfin Stopped e2 2") != std::string::npos, "closing VeyAmux tells it too");
    struct stat st{}; check(stat((folder + "/servers.json").c_str(), &st) == 0 && (st.st_mode & 077) == 0, "the servers' file is for VeyAmux only");
    { MediaLibrary m; m.open(MediaLibrary::Kind::Jellyfin, folder); check(ready(m, 5) && !m.view().signIn, "signed in the next time too");
      m.open(MediaLibrary::Kind::Plex, folder); check(until([&] { return m.view().code == "QX4T" && m.view().address == "plex.tv/link"; }), "Plex: the code"); check(ready(m, 4) && m.view().path[0] == "Attic", "signed in, at the address that answers"); check(find(m, "Music") < 0 && into(m, "Films") && into(m, "All") && m.view().items.size() == 8, "its films");
      m.want(0); check(until([&] { return m.view().items[0].pictureFile[0] == '/'; }), "a picture"); MediaSource s; check(m.play(m.view().items[1], false, s) && s.start == 6 && s.url == at + "/library/parts/2/file.mkv", "a film"); check(until([&] { return m.parts().size() == 1; }), "its intro"); m.progress(9.5, 10, false); m.stop(); check(until([&] { return file(log).find("plex stopped 2 10\nplex seen 2") != std::string::npos; }), "seen is told");
      while (m.back()) ready(m);
      ready(m, 4); m.find("sea"); check(ready(m, 2) && m.view().items.size() == 2 && m.view().items[0].kind == MediaItem::Video && m.view().items[1].kind == MediaItem::Folder, "a search in Plex: no music"); while (m.back()) ready(m);
      check(ready(m, 4) && into(m, "Continue watching") && m.view().items.size() == 3 && !m.view().items[2].wide && m.view().items[2].picture.find("%2F70%2F") != std::string::npos && m.view().items[2].picture.find("width=320") != std::string::npos, "and in Plex"); while (m.back()) ready(m);
      ready(m, 4); m.enter(find(m, "Sign out")); check(until([&] { return m.view().signIn; }) && file(folder + "/servers.json").find("PXKEY") == std::string::npos, "signed out: the key is gone"); m.open(MediaLibrary::Kind::Jellyfin, folder); check(ready(m, 5), "Jellyfin is still there");
      for (int i = 0; i < 30; ++i) { m.enter(1); m.back(); m.open(i % 2 ? MediaLibrary::Kind::Plex : MediaLibrary::Kind::Jellyfin, folder); } check(true, "in and out quickly"); }
    { const std::string home = folder.substr(0, folder.rfind('/')), at1 = home + "/films", show = at1 + "/Show"; mkdir(home.c_str(), 0777); mkdir(at1.c_str(), 0777); mkdir(show.c_str(), 0777);
      const auto write = [](const std::string &p, const std::string &t) { std::ofstream f(p, std::ios::binary); f << t; };
      for (const char *n : { "/Show S01E10.mkv", "/Show S01E2.mkv", "/Show S01E1.mkv", "/._Show S01E1.mkv", "/notes.txt" }) write(show + n, std::string(3000000, 'x'));
      write(show + "/Show S01E1.da.srt", "1\n00:00:01,000 --> 00:00:02,000\nBl\xe5 b\xe6r\n"); write(show + "/Show S01E1.en.srt", "x"); write(show + "/Show S01E10.srt", "y"); write(at1 + "/Film 2020.mp4", "f"); write(at1 + "/Film 2020.jpg", "j");
      MediaLibrary m; m.open(MediaLibrary::Kind::Files, folder); check(ready(m) && m.view().items.size() >= 1 && m.view().items[0].key == at1 && find(m, "Sign out") < 0 && find(m, "Continue watching") < 0, "films of one's own: where they lie");
      m.enter(0); check(ready(m, 2) && m.view().items.size() == 2 && m.view().items[0].title == "Show" && m.view().items[1].pictureFile == at1 + "/Film 2020.jpg" && !m.view().items[1].episode, "a folder, and a film with its picture");
      check(into(m, "Show") && m.view().items.size() == 3 && m.view().items[1].title == "Show S01E2" && m.view().items[2].title == "Show S01E10" && m.view().items[2].sub == "3 MB" && m.view().items[0].episode, "in the order people count in, and only films");
      MediaSource s; MediaItem n; std::vector<std::pair<std::string, std::string>> t; check(m.play(m.view().items[0], false, s) && s.url == show + "/Show S01E1.mkv" && s.headers.empty() && s.start == 0 && m.next(n) && n.title == "Show S01E2", "one is played, and the next is known");
      check(until([&] { if (t.empty()) t = m.takeSubtitles(); return t.size() == 2; }) && t[0].first == "da" && t[0].second.find("Bl\xc3\xa5 b\xc3\xa6r") != std::string::npos && t[1].first == "en", "the subtitles beside it, an old file too");
      m.progress(100, 1000, false); m.stop(); m.play(n, false, s); m.progress(950, 1000, false); m.stop(); check(until([&] { return file(folder + "/films.json").find("Show S01E2") != std::string::npos; }), "where one is, is kept"); m.again();
      check(ready(m, 3) && m.view().items[0].resume == 100 && m.view().items[1].played && m.view().items[1].resume == 0, "how far, and what is seen"); while (m.back()) ready(m); check(ready(m, 2) && into(m, "Continue watching") && m.view().items.size() == 1 && m.view().items[0].resume == 100, "and it is found again"); }
    { MediaLibrary m; m.open(MediaLibrary::Kind::Files, folder); check(ready(m, 2) && find(m, "Continue watching") == 0 && file(folder + "/servers.json").find("files") == std::string::npos, "the next time too, and it is no server"); }
    check(file(log).find("KEY IN ADDRESS") == std::string::npos && said.find("KEY") == std::string::npos, "no key in an address or in the log");
    std::printf("%s\n", wrong ? "FAILED" : "all right"); return wrong != 0;
}
