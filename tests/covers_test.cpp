// The retro games: what is a game and what is not, what they are called, games on several discs, and their box art. covers_test FOLDER LOG
#include "../app/library.h"
#include "../app/media/net.h"
#include "../app/retro.h"
#include "../app/titles.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace vey;
namespace fs = std::filesystem;
namespace vey {
void logLine(const char *f, ...) { va_list a; va_start(a, f); std::printf("    "); std::vprintf(f, a); std::printf("\n"); va_end(a); }
std::string RetroPlayer::stem(const std::string &path) { const size_t s = path.rfind('/'); std::string n = s == std::string::npos ? path : path.substr(s + 1); const size_t d = n.rfind('.'); if (d != std::string::npos && d) n.resize(d); return n; }
}
static int bad = 0;
static void check(bool ok, const char *what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
static std::string root;
static void put(const std::string &p, const std::string &t = "x") { fs::create_directories(fs::path(root + "/" + p).parent_path()); std::ofstream(root + "/" + p) << t; }
static std::string text(const std::string &p) { std::ifstream f(p); return { std::istreambuf_iterator<char>(f), {} }; }
static bool until(const std::function<bool()> &f) { for (int i = 0; i < 400; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(25)); } return false; }
static RetroSystem of(Library &l, const std::string &id) { for (const RetroSystem &s : l.list()) if (s.id == id) return s; return {}; }
static std::string names(const RetroSystem &s) { std::string o; for (const RetroFile &g : s.games) o += (o.empty() ? "" : "|") + g.name; return o; }

int main(int, char **v) {
    using namespace titles;
    for (const char *b : { "syscard3.pce", "SYSCARD3U.PCE", "scph5501.bin", "SCPH-1001.bin", "neogeo.zip", "[BIOS] X (USA).gba", "bios_E.sms", "Super Game Boy (USA).sfc", "SGB1.sfc", "Game Genie (USA).nes", "gba_bios.bin", "mpr-17933.bin", "kick34005.A500", "dc_boot.bin", "bios_CD_U.bin", "bios.min", "X (BIOS).md", "namcoc75.zip", "7800 BIOS (U).rom", "Sega CD BIOS 1.10.bin" }) if (!titles::bios(b) && std::string(b) != "SCPH-1001.bin") check(false, b);
    for (const char *g : { "Biohazard (Japan).cue", "Bioshock.iso", "bios.hock.nes" + 5, "Super Mario Bros.nes", "Kick Off 2.adf", "sgbeans.sfc", "sf2.zip", "pgm2.zip", "Coleco Tennis.col", "Firm.nes", "Naomi's Day.nes", "Tetris.gb", "" }) if (titles::bios(g)) check(false, g);
    check(!bad, "BIOS files are told from games");
    check(display("Legend of Zelda, The - Link's Awakening (USA, Europe) [!]") == "The Legend of Zelda - Link's Awakening" && display("Tetris (World) (Rev 1)") == "Tetris" && display("(USA)") == "(USA)" && display("Hello, World") == "Hello, World" && display("Broken (USA") == "Broken (USA", "titles");
    std::string r; check(disc("Metal Tale (USA) (Disc 2)", r) == 2 && r == "Metal Tale (USA)" && disc("A (Disk 1 of 3) (En)", r) == 1 && r == "A (En)" && disc("A [CD12]", r) == 12 && disc("A (Discovery)", r) == 0 && disc("Disc 1", r) == 0, "discs");
    const std::vector<std::string> n = { "Tetris (Japan) (Beta)", "Tetris (World) (Rev 1)", "Pokemon - Blue Version (USA, Europe)", "Legend of Zelda, The - Link's Awakening (France)", "Legend of Zelda, The - Link's Awakening (USA, Europe)", "Tom _ Jerry (USA)" };
    check(artFor("Tetris", n) == n[1] && artFor("Tetris (Japan)", n) == n[0] && artFor("Pokémon - Blue Version", n) == n[2] && artFor("The Legend of Zelda - Link's Awakening (France)", n) == n[3] && artFor("Zelda", n).empty() && artFor("Tom & Jerry (USA)", n) == n[5] && artFor("()", n).empty(), "box art is found under its own name");
    int none = 0; for (const System &s : systems()) if (std::string(s.files) != "=" && collections(s.id).empty()) { ++none; std::printf("    no collection: %s\n", s.id); } check(!none, "every system has a collection");

    root = v[1]; const std::string home = root + "/data";
    put("data/games/gb/Tetris.gb"); put("data/games/gb/Zelda, The (USA).gb"); put("data/games/gb/Zelda, The (Europe).gb"); put("data/games/gb/Legend of Zelda, The - Link's Awakening.zip"); put("data/games/gb/Own.gb"); put("data/games/gb/Own.png"); put("data/games/gb/Nowhere.gb"); put("data/games/gb/gb_bios.bin"); put("data/games/gb/SGB1.gb"); put("data/games/gb/BIOS/anything.gb"); put("data/games/gb/more/Deep.gb");
    for (const char *d : { "1", "2" }) { const std::string s = std::string("Metal Tale (USA) (Disc ") + d + ")"; put("data/games/psx/" + s + ".cue", "FILE \"" + s + ".bin\" BINARY\n"); put("data/games/psx/" + s + ".bin"); }
    put("data/games/psx/Half (Disc 2).chd"); put("data/games/psx/SCPH5501.BIN", "sony"); put("data/bios/scph5500.bin", "mine"); put("data/games/psx/scph5500.bin", "other");
    put("data/games/arcade/sf2.zip"); put("data/games/arcade/sf2ce.zip"); put("data/games/arcade/neogeo.zip", "neo"); put("data/games/arcade/mybios.zip"); put("data/games/arcade/tmnt.zip"); put("data/games/arcade/unheard.zip"); put("data/games/fds/disksys.rom"); put("data/games/fds/Real.fds");
    net::start("");
    {
        Library l; l.titleRoot = root + "/app"; fs::create_directories(l.titleRoot); l.roots = { home }; l.scan(); check(until([&] { return l.ready() && !l.looking(); }), "looked");
        check(names(of(l, "gb")) == "Deep|Nowhere|Own|Tetris|The Legend of Zelda - Link's Awakening|Zelda, The (Europe)|Zelda, The (USA)", names(of(l, "gb")).c_str());
        const RetroSystem psx = of(l, "psx"); check(names(psx) == "Half|Metal Tale" && psx.games[1].path == home + "/lists/psx/Metal Tale (USA) (Disc 1).m3u" && text(psx.games[1].path) == home + "/games/psx/Metal Tale (USA) (Disc 1).cue\n" + home + "/games/psx/Metal Tale (USA) (Disc 2).cue\n", "two discs are one game");
        check(text(home + "/bios/SCPH5501.BIN") == "sony" && text(home + "/bios/scph5500.bin") == "mine" && text(home + "/bios/neogeo.zip") == "neo" && fs::exists(home + "/bios/anything.gb") && fs::exists(home + "/games/psx/SCPH5501.BIN"), "BIOS files are copied to where they are looked for, and never over another");
        check(of(l, "fds").biosFound && names(of(l, "fds")) == "Real", "a system whose BIOS file lay among its games can be played");
        check(until([&] { return names(of(l, "arcade")).find("Teenage") != std::string::npos && !l.fetching().busy; }), "the arcade games get their names by themselves");
        check(names(of(l, "arcade")) == "Street Fighter II: The World Warrior (USA 910206)|Street Fighter II: The World Warrior (World 910522)|Teenage & Mutant|unheard", names(of(l, "arcade")).c_str());
        check(text(v[2]).find("Named_Boxarts") == std::string::npos && !l.fetching().over, "no box art is asked for before somebody wants it");
        const int before = l.changes(); l.covers(true); check(until([&] { return l.fetching().over; }), "box art is fetched"); const auto f = l.fetching(); std::printf("    %d of %d, %d\n", f.at, f.of, f.got);
        const auto pic = [&](const char *id, const std::string &name) { for (const RetroFile &g : of(l, id).games) if (g.name == name) return g.picture; return std::string("?"); };
        check(f.got == 6 && f.at == f.of && l.changes() > before, "six of them");
        check(pic("gb", "Tetris") == home + "/covers/gb/Tetris.png" && text(pic("gb", "Tetris")).compare(1, 3, "PNG") == 0 && !pic("gb", "The Legend of Zelda - Link's Awakening").empty() && pic("gb", "Own") == home + "/games/gb/Own.png" && pic("gb", "Nowhere").empty() && !pic("psx", "Metal Tale").empty() && !pic("arcade", "Teenage & Mutant").empty() && !pic("arcade", "Street Fighter II: The World Warrior (World 910522)").empty(), "each its own, and people's own come first");
        l.scan(); until([&] { return !l.looking(); }); check(!pic("gb", "Tetris").empty() && !pic("psx", "Metal Tale").empty() && !pic("arcade", "Teenage & Mutant").empty(), "they are there the next time");
        std::ofstream(v[2]) << ""; l.covers(false); until([&] { return l.fetching().over; }); check(l.fetching().of == 0 && text(v[2]).empty(), "what is not there is not asked for again by itself");
        l.covers(true); until([&] { return l.fetching().over; }); check(l.fetching().of > 0 && text(v[2]).find("Nowhere") != std::string::npos && l.fetching().got == 0, "but when somebody asks");
        l.covers(true);                                // (and VeyAmux closes)
    }
    {   setenv("VEYAMUX_THUMBS", "http://127.0.0.1:1", 1); setenv("VEYAMUX_THUMBS_RAW", "http://127.0.0.1:1", 1); setenv("VEYAMUX_THUMBS_API", "http://127.0.0.1:1", 1); fs::remove_all(home + "/covers");
        Library l; l.titleRoot = root + "/app"; l.roots = { home }; l.scan(); until([&] { return l.ready() && !l.looking() && !l.fetching().busy; }); l.covers(false); check(until([&] { return l.fetching().over; }) && l.fetching().got == 0 && !fs::exists(home + "/covers/missing.txt") && names(of(l, "arcade")).find("sf2") != std::string::npos, "without a network everything else goes on"); }
    std::printf(bad ? "%d FAILED\n" : "all is well\n", bad); return bad != 0;
}
