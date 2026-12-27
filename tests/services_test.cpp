// The Remote Play and Streaming pages: which apps they find, and that no game is taken for one.
#include <cstdio>
#include <cstdlib>
#include "../app/services.h"
using namespace vey;
static int bad;
static void check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static const ServiceEntry *named(const std::vector<ServiceEntry> &all, const char *name) { for (const ServiceEntry &s : all) if (s.name == name) return &s; return nullptr; }
int main() {
    const std::vector<Game> on{ { "PPSA00001", "Max Payne", 1 }, { "PPSA00002", "NETFLIX", 9, true }, { "PPSA00003", "Disney+ ", 0, true }, { "PPSA00004", "Disney Dreamlight Valley", 1 }, { "PPSA00005", "DRTV", 3, true }, { "PPSA99002", "Anything", 7 },
        { "PPSA12345", "PSBox Cloud Gaming 1.7", 2 }, { "PPSA00006", "Plexus", 1 }, { "PPSA00007", "Twitch\xe2\x84\xa2", 1, true }, { "CUSA00001", "Moonlighter", 1 }, { "CUSA00002", "MAX", 1, true }, { "PPSA85300", "VLC", 4, true } };
    const auto r = findServices(on, false), s = findServices(on, true);
    check(r.size() == remoteServices().size() && r[0].id == "PPSA99002" && r[0].name == "Moonlight" && r[0].picture == 7 && r[1].id == "PPSA12345", "Remote Play: the installed ones come first");
    check(named(r, "GeForce NOW") && named(r, "GeForce NOW")->id.empty() && !named(r, "GeForce NOW")->from.empty(), "one that is missing says where it comes from");
    check(s.size() == streamServices().size() + 1 && named(s, "Netflix")->id == "PPSA00002" && named(s, "Disney+")->id == "PPSA00003" && named(s, "Twitch")->id == "PPSA00007" && named(s, "HBO Max")->id == "CUSA00002" && named(s, "VLC")->id == "PPSA85300", "Streaming: found by name, however it is written");
    check(named(s, "DRTV") && named(s, "DRTV")->id == "PPSA00005" && named(s, "Plex")->id.empty(), "every other media app of the console is there too");
    int games = 0; for (const Game &g : on) if (!isService(g)) ++games;
    check(games == 4 && !isService(on[0]) && !isService(on[3]) && !isService(on[7]) && !isService(on[9]), "games stay games");
    check(findServices({}, false).size() == 4 && findServices({}, true).size() == streamServices().size(), "nothing installed: all are shown as missing");
    return bad != 0;
}
