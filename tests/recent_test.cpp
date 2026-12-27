// The games that were played last: newest first, five of them, whatever kind they are.
#include <cstdio>
#include <fstream>
#include "../app/recent.h"
using namespace vey;
static int bad;
static void check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
int main(int, char **v) {
    const std::string dir = v[1], file = dir + "/recent.txt", rom = dir + "/a game.nes"; { std::ofstream(rom) << "x"; } std::remove(file.c_str());
    Recent r; r.open(file); check(r.newest({}, false).empty(), "nothing yet");
    r.add({ Played::Console, "PPSA00001", "", "Old name", "", 100 }); r.add({ Played::Retro, rom, "nes", "A\tgame\n", "", 200 }); r.add({ Played::Retro, dir + "/gone.nes", "nes", "Gone", "", 900 }); r.add({ Played::Pc, "7", "pc1", "Doom", "", 300 });
    r.add({ Played::Xbox, "HALO", "", "Halo", "", 250 }); r.add({ Played::Gfn, "42", "", "Witcher", "", 260 }); r.add({ Played::Console, "PPSA00009", "", "Deleted", "", 800 });
    auto n = r.newest({}, false); check(n.size() == 5 && n[0].name == "Deleted" && n[1].name == "Doom" && n[2].kind == Played::Gfn && n[4].name == "A game ", "newest first; a file that is gone is left out");
    std::vector<Game> on{ { "PPSA00001", "New name", 1, false, 280 }, { "CUSA00002", "Elsewhere", 1, false, 1000 }, { "PPSA00003", "Never", 1, false, 0 }, { "PPSA00004", "Films", 1, true, 5000 } };
    n = r.newest(on, true); check(n.size() == 5 && n[0].id == "CUSA00002" && n[1].name == "Doom" && n[2].name == "New name", "played outside VeyAmux; deleted, never played, and no media app");
    r.add({ Played::Pc, "7", "pc1", "Doom", "", 0 }); n = r.newest(on, true); check(n[0].name == "Doom" && n[1].id == "CUSA00002" && n.size() == 5, "played again: first, and only once");
    Recent again; again.open(file); const auto a = again.newest(on, true); bool same = a.size() == n.size(); for (size_t i = 0; same && i < a.size(); ++i) same = a[i] == n[i] && a[i].when == n[i].when && a[i].name == n[i].name; check(same, "kept in the file");
    for (int i = 0; i < 100; ++i) r.add({ Played::Xbox, std::to_string(i), "", "x", "", 2000 + i });
    std::ifstream f(file); int lines = 0; for (std::string l; std::getline(f, l);) ++lines; check(lines == 40, "the file does not grow for ever");
    check(Recent::read("xbox\t1\nfoo\t1\ta\tb\tc\td\nretro\tx\t\t\t\t\n\n\t\t\t\t\t").empty(), "a broken file does no harm");
    return bad != 0;
}
