#include "library.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "media/net.h"
#include "retro.h"
#include "titles.h"

namespace vey {

bool goesBack(const std::string &system) {
    static const std::set<std::string> all{ "nes", "fds", "snes", "gb", "gbc", "gba", "vb", "gameandwatch", "pokemini", "megadrive", "mastersystem", "gamegear", "sg1000", "32x", "pcengine", "supergrafx", "ngp", "wonderswan", "supervision", "atari2600", "atari5200", "atari7800", "atarilynx", "coleco", "intellivision", "vectrex", "odyssey2" };
    return all.count(system) != 0;
}
const std::vector<System> &systems() {
    static const std::vector<System> s = {
        { "nes", "NES / Famicom", "nes,famicom,fc", "nes|unf|unif", "fceumm,nestopia,mesen", "", "" },
        { "fds", "Famicom Disk System", "fds", "fds", "fceumm,nestopia,mesen", "disksys.rom", "" },
        { "snes", "Super Nintendo", "snes,sfc,superfamicom,supernintendo", "sfc|smc|swc|fig|bs", "snes9x,bsnes,mesen-s", "", "" },
        { "gb", "Game Boy", "gb,gameboy", "gb|dmg", "gambatte,sameboy,mgba", "", "gb_bios.bin" },
        { "gbc", "Game Boy Color", "gbc,gameboycolor", "gbc|gb", "gambatte,sameboy,mgba", "", "gbc_bios.bin" },
        { "gba", "Game Boy Advance", "gba,gameboyadvance", "gba", "mgba,vba_next,gpsp", "", "gba_bios.bin" },
        { "n64", "Nintendo 64", "n64,nintendo64", "z64|n64|v64", "mupen64plus_next", "", "" },
        { "nds", "Nintendo DS", "nds,ds", "nds", "melonds,desmume", "", "bios7.bin|bios9.bin|firmware.bin" },
        { "vb", "Virtual Boy", "vb,virtualboy", "vb|vboy", "mednafen_vb", "", "" },
        { "psp", "PSP", "psp", "iso|cso|chd|pbp|prx|elf", "ppsspp", "", "" },
        { "gameandwatch", "Game & Watch", "gameandwatch,gw", "mgw", "gw", "", "" },
        { "pokemini", "Pokémon Mini", "pokemini", "min", "pokemini", "", "bios.min" },
        { "megadrive", "Mega Drive / Genesis", "megadrive,md,genesis", "md|gen|smd|bin", "genesis_plus_gx,picodrive,clownmdemu", "", "" },
        { "mastersystem", "Master System", "mastersystem,sms", "sms|bin", "gearsystem,genesis_plus_gx,picodrive", "", "" },
        { "gamegear", "Game Gear", "gamegear,gg", "gg", "gearsystem,genesis_plus_gx", "", "" },
        { "sg1000", "SG-1000", "sg1000,sg-1000", "sg|bin", "gearsystem,genesis_plus_gx", "", "" },
        { "megacd", "Mega-CD / Sega CD", "megacd,segacd", "cue|chd|iso|m3u", "genesis_plus_gx,picodrive,clownmdemu", "", "bios_CD_E.bin|bios_CD_U.bin|bios_CD_J.bin", true },
        { "32x", "Sega 32X", "32x,sega32x", "32x|bin", "picodrive", "", "" },
        { "saturn", "Sega Saturn", "saturn,segasaturn", "cue|chd|ccd|m3u|toc", "mednafen_saturn", "sega_101.bin|mpr-17933.bin", "", true },
        { "dreamcast", "Dreamcast", "dreamcast,dc", "gdi|cdi|chd|cue|m3u", "flycast", "", "dc/dc_boot.bin|dc/dc_flash.bin", true },
        { "psx", "PlayStation", "psx,ps1,playstation", "cue|chd|pbp|m3u|ccd|exe|toc", "pcsx_rearmed,mednafen_psx", "", "scph5500.bin|scph5501.bin|scph5502.bin", true },
        { "pcengine", "PC Engine / TurboGrafx-16", "pcengine,pce,tg16,turbografx16", "pce", "mednafen_pce_fast,mednafen_pce,mednafen_supergrafx", "", "" },
        { "pcenginecd", "PC Engine CD", "pcenginecd,pcecd,tgcd,turbografxcd", "cue|chd|ccd|m3u|toc", "mednafen_pce_fast,mednafen_pce,mednafen_supergrafx", "syscard3.pce", "", true },
        { "supergrafx", "SuperGrafx", "supergrafx,sgfx", "sgx|pce", "mednafen_supergrafx,mednafen_pce", "", "" },
        { "pcfx", "PC-FX", "pcfx,pc-fx", "cue|chd|ccd|toc", "mednafen_pcfx", "pcfx.rom", "", true },
        { "neogeocd", "Neo Geo CD", "neogeocd,ngcd", "cue|chd", "neocd", "neocd/neocd_z.rom|neocd/neocd_f.rom|neocd/neocd_sz.rom|neocd/front-sp1.bin|neocd/top-sp1.bin|neocd/neocd.bin|neocd/uni-bioscd.rom", "", true },
        { "ngp", "Neo Geo Pocket", "ngp,ngpc,neogeopocket", "ngp|ngc|ngpc|npc", "mednafen_ngp", "", "" },
        { "arcade", "Arcade", "arcade,fbneo,neogeo,mame,cps1,cps2,cps3", "zip|7z", "fbneo,mame2003_plus,mame", "", "neogeo.zip" },
        { "wonderswan", "WonderSwan / Color", "wonderswan,ws,wonderswancolor,wsc", "ws|wsc|pc2", "mednafen_wswan", "", "" },
        { "supervision", "Watara Supervision", "supervision", "sv|bin", "potator", "", "" },
        { "atari2600", "Atari 2600", "atari2600,a2600", "a26|bin", "stella,stella2014", "", "" },
        { "atari5200", "Atari 5200", "atari5200,a5200", "a52|bin", "a5200,atari800", "", "5200.rom" },
        { "atari7800", "Atari 7800", "atari7800,a7800", "a78|bin", "prosystem", "", "7800 BIOS (U).rom" },
        { "atarilynx", "Atari Lynx", "atarilynx,lynx", "lnx|lyx|o", "handy", "", "lynxboot.img" },
        { "atarijaguar", "Atari Jaguar", "atarijaguar,jaguar", "j64|jag|rom", "virtualjaguar", "", "" },
        { "atari800", "Atari 8-bit", "atari800,atarixl", "xex|atr|car|cas|xfd|atx", "atari800", "", "ATARIXL.ROM|ATARIBAS.ROM" },
        { "coleco", "ColecoVision", "coleco,colecovision", "col|cv|rom|bin", "gearcoleco,bluemsx", "colecovision.rom", "" },
        { "intellivision", "Intellivision", "intellivision,intv", "int|bin|rom", "freeintv", "exec.bin", "grom.bin" },
        { "vectrex", "Vectrex", "vectrex", "vec|bin", "vecx", "", "" },
        { "odyssey2", "Odyssey² / Videopac", "odyssey2,videopac", "bin", "o2em", "o2rom.bin|c52.bin|g7400.bin|jopac.bin", "" },
        { "c64", "Commodore 64", "c64", "d64|d81|g64|t64|tap|prg|crt|m3u", "vice_x64,vice_x64sc", "", "" },
        { "amiga", "Amiga", "amiga", "adf|adz|ipf|hdf|lha|m3u", "puae", "", "kick34005.A500|kick40068.A1200" },
        { "zxspectrum", "ZX Spectrum", "zxspectrum,spectrum", "tap|tzx|z80|sna|szx|trd|scl|dsk", "fuse", "", "" },
        { "amstradcpc", "Amstrad CPC", "amstradcpc,cpc", "dsk|sna|cdt|tap|voc|cpr|m3u", "cap32", "", "" },
        { "msx", "MSX", "msx,msx1,msx2", "rom|ri|mx1|mx2|dsk|cas", "bluemsx", "", "" },
        { "x1", "Sharp X1", "x1", "dx1|2d|2hd|tfd|d88|88d|hdm|xdf|dup|tap|cmd", "x1", "xmil/IPLROM.X1|xmil/IPLROM.X1T", "" },
        { "pc98", "NEC PC-98", "pc98", "d98|98d|fdi|fdd|2hd|tfd|d88|88d|hdm|xdf|dup|cmd|hdi|thd|nhd|hdd|hdn", "np2kai", "", "np2kai/bios.rom|np2kai/font.bmp|np2kai/FONT.ROM" },
        { "dos", "DOS", "dos,pc", "zip|dosz|exe|com|bat|iso|cue|m3u", "dosbox_pure", "", "" },
        { "3do", "3DO", "3do", "iso|chd|cue|bin", "opera", "panafz10.bin|panafz1.bin|goldstar.bin", "", true },
        { "doom", "Doom", "doom,prboom", "wad|iwad|pwad", "prboom", "", "" },
        { "quake", "Quake", "quake", "pak", "tyrquake", "", "" },
        // (games in themselves: they are their own core)
        { "mrboom", "Mr. Boom", "mrboom", "=", "mrboom", "", "" },
        { "2048", "2048", "2048", "=", "2048", "", "" },
    };
    return s;
}

namespace {

std::vector<std::string> split(const std::string &s, char at) { std::vector<std::string> o; size_t b = 0; for (;;) { const size_t e = s.find(at, b); const std::string w = s.substr(b, e == std::string::npos ? e : e - b); if (!w.empty()) o.push_back(w); if (e == std::string::npos) return o; b = e + 1; } }
std::string lower(std::string s) { for (char &c : s) c = char(std::tolower(uint8_t(c))); return s; }
std::string extension(const std::string &n) { const size_t d = n.find_last_of("./"); return d == std::string::npos || n[d] == '/' ? "" : lower(n.substr(d + 1)); }
bool exists(const std::string &p, bool folder = false) { struct stat s; return stat(p.c_str(), &s) == 0 && (!folder || S_ISDIR(s.st_mode)); }
struct Item { std::string name; bool folder; };
std::vector<Item> read(const std::string &folder) {
    std::vector<Item> o;
    DIR *d = opendir(folder.c_str());
    if (!d) return o;
    while (const dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;        // (also the "._" files a Mac leaves)
        struct stat s;
        if (stat((folder + "/" + n).c_str(), &s) == 0) o.push_back({ n, S_ISDIR(s.st_mode) != 0 });
    }
    closedir(d);
    std::sort(o.begin(), o.end(), [](const Item &a, const Item &b) { return lower(a.name) < lower(b.name); });
    return o;
}
bool make(const std::string &folder) { if (!exists(folder, true) && mkdir(folder.c_str(), 0777) != 0) return false; chmod(folder.c_str(), 0777); return true; }
// a file, whatever the case its name is written in (BIOS files come in both)
bool find(const std::string &root, const std::string &file) {
    if (exists(root + "/" + file)) return true;
    std::string at = root;
    for (const std::string &part : split(file, '/')) {
        bool found = false;
        for (const Item &i : read(at)) if (lower(i.name) == lower(part)) { at += "/" + i.name; found = true; break; }
        if (!found) return false;
    }
    return true;
}

std::string whole(const std::string &file) { std::ifstream f(file, std::ios::binary); return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; }
bool put(const std::string &file, const std::string &text) {
    const std::string part = file + ".part"; { std::ofstream f(part, std::ios::binary); f << text; if (!f.flush()) return false; }
    chmod(part.c_str(), 0666); return std::rename(part.c_str(), file.c_str()) == 0;
}
bool picture(const std::string &b) { return b.compare(0, 4, "\x89PNG") == 0 || b.compare(0, 3, "\xff\xd8\xff") == 0; }

// the files the cores want by exactly these names: never games, whatever folder they lie in
bool wanted(const std::string &file) {
    static const std::set<std::string> all = [] { std::set<std::string> o; for (const System &s : systems()) for (const char *l : { s.bios, s.optional }) for (const std::string &f : split(l, '|')) o.insert(lower(f.substr(f.rfind('/') + 1))); return o; }();
    return all.count(lower(file)) != 0;
}
void keepBios(const std::string &folder, std::vector<std::string> &bios, int depth) {
    for (const Item &i : read(folder)) if (i.folder) { if (depth < 2) keepBios(folder + "/" + i.name, bios, depth + 1); } else bios.push_back(folder + "/" + i.name);
}

// the games in a folder and the folders in it; the parts of a disc that its .cue or .m3u names are not games themselves, and neither are BIOS files (`bios`)
void games(const std::string &folder, const std::string &types, bool zips, std::vector<RetroFile> &out, std::vector<std::string> &bios, int depth) {
    std::set<std::string> parts; std::vector<RetroFile> here;
    const std::vector<Item> items = read(folder);
    for (const Item &i : items) {
        const std::string path = folder + "/" + i.name;
        if (i.folder) { const std::string n = lower(i.name); if (titles::biosFolder(n)) keepBios(path, bios, 0); else if (depth < 3 && n != "images" && n != "media" && n != "saves") games(path, types, zips, out, bios, depth + 1); continue; }
        const std::string e = extension(i.name);
        if (e == "cue" || e == "m3u" || e == "toc" || e == "ccd") {
            if (e == "ccd") { const std::string s = lower(RetroPlayer::stem(i.name)); parts.insert(s + ".img"); parts.insert(s + ".sub"); parts.insert(s + ".bin"); }
            std::ifstream f(path);
            int lines = 0;
            for (std::string l; std::getline(f, l) && ++lines < 2000;) {
                while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
                if (e == "m3u") { if (!l.empty() && l[0] != '#') { const size_t s = l.find_last_of("/\\"); parts.insert(lower(s == std::string::npos ? l : l.substr(s + 1))); } }
                else if (const size_t a = l.find('"'), b = l.rfind('"'); a != std::string::npos && b > a) parts.insert(lower(l.substr(a + 1, b - a - 1)));
            }
        }
        if (wanted(i.name) || titles::bios(i.name)) { bios.push_back(path); continue; }
        if (types.empty() ? e == "png" || e == "jpg" || e == "jpeg" || e == "txt" || e == "xml" : ("|" + types + "|").find("|" + e + "|") == std::string::npos && !(zips && e == "zip")) continue;
        here.push_back({ RetroPlayer::stem(i.name), path, "", "" });
    }
    for (RetroFile &g : here) {
        const std::string file = g.path.substr(folder.size() + 1);
        if (parts.count(lower(file))) continue;
        for (const char *place : { "/", "/images/", "/media/" }) for (const char *type : { ".png", ".jpg", ".jpeg", "-image.png", "-image.jpg" })
            if (g.picture.empty() && exists(folder + place + g.name + type)) g.picture = folder + place + g.name + type;
        out.push_back(g);
    }
}

// a game on several discs is one game: a list with its discs, which the core opens. It is named like the first disc, so what was saved before is still found
void oneOfDiscs(std::vector<RetroFile> &all, const std::string &lists) {
    std::map<std::string, std::vector<std::pair<int, size_t>>> discs;
    for (size_t i = 0; i < all.size(); ++i) {
        const std::string &p = all[i].path, e = extension(p); std::string rest; if (e == "m3u" || e == "zip") continue;
        if (const int n = titles::disc(RetroPlayer::stem(p), rest)) discs[p.substr(0, p.rfind('/') + 1) + lower(rest)].push_back({ n, i });
    }
    std::set<size_t> gone;
    for (auto &[name, d] : discs) {
        std::sort(d.begin(), d.end()); bool row = d.size() > 1; for (size_t i = 0; i < d.size(); ++i) row = row && d[i].first == int(i) + 1;        // (two dumps of the same disc stay as they are)
        if (!row || !make(lists)) continue;
        std::string text; for (const auto &one : d) text += all[one.second].path + '\n';
        RetroFile &first = all[d[0].second]; const std::string list = lists + "/" + RetroPlayer::stem(first.path) + ".m3u"; if (whole(list) != text && !put(list, text)) continue;
        for (size_t i = 1; i < d.size(); ++i) { gone.insert(d[i].second); if (first.picture.empty()) first.picture = all[d[i].second].picture; }
        first.path = list;
    }
    std::vector<RetroFile> keep; for (size_t i = 0; i < all.size(); ++i) if (!gone.count(i)) keep.push_back(std::move(all[i]));
    all = std::move(keep);
}

// what the games are called on the screen: without "(USA)" and the like, unless two would then be called the same
void name(RetroSystem &r, const std::map<std::string, titles::Arcade> &arcade) {
    std::map<std::string, int> same;
    if (!arcade.empty()) r.games.erase(std::remove_if(r.games.begin(), r.games.end(), [&](const RetroFile &g) { const auto a = arcade.find(lower(RetroPlayer::stem(g.path))); return a != arcade.end() && a->second.bios; }), r.games.end());
    for (RetroFile &g : r.games) { const std::string s = RetroPlayer::stem(g.path); const auto a = arcade.find(lower(s)); g.look = a == arcade.end() ? s : a->second.title; g.name = titles::display(g.look); ++same[lower(g.name)]; }
    for (RetroFile &g : r.games) if (same[lower(g.name)] > 1) g.name = g.look;
    std::sort(r.games.begin(), r.games.end(), [](const RetroFile &a, const RetroFile &b) { const std::string x = lower(a.name), y = lower(b.name); return x != y ? x < y : a.path < b.path; });
}

// the free files some cores need (cores/system): copied where people's own BIOS files are, never over one of those
void bring(const std::string &from, const std::string &to) {
    for (const Item &i : read(from)) {
        const std::string a = from + "/" + i.name, b = to + "/" + i.name;
        if (i.folder) { if (make(b)) bring(a, b); continue; }
        if (exists(b) || i.name == "README.txt") continue;
        std::ifstream in(a, std::ios::binary); { std::ofstream out(b, std::ios::binary); out << in.rdbuf(); }
        chmod(b.c_str(), 0666);
    }
}

std::string coverOf(const std::string &home, const std::string &system, const std::string &game) { return home + "/covers/" + system + "/" + titles::artFile(RetroPlayer::stem(game)) + ".png"; }
std::string outside(const char *name, const char *own) {
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv(name)) return t;
#else
    (void)name;
#endif
    return own;
}

const char *const kReadme =
    "VeyAmux for PS5 - your own files go here\n\n"
    "games/<system>/   your games, for example games/snes/My Game.sfc (a .zip is fine; games on a disc: .chd, or .cue with its .bin files)\n"
    "bios/             BIOS files, with exactly the names VeyAmux shows on the Retro games page\n"
    "cores/            your own libretro cores, built for the PS5: NAME_libretro.so\n"
    "                  A core VeyAmux does not know: put its games in games/NAME/ and it appears as a system of its own.\n"
    "covers/           the box art VeyAmux fetches (a picture with the game's own name beside the game comes before it)\n"
    "options/          the settings of every core that has run, as text you can change\n"
    "saves/ states/    what the games have saved, and where you left them\n"
    "veyamux.log       what happened last time: send it when something does not work\n\n"
    "The same folders work on a USB drive, in a folder named veyamux.\n"
    "VeyAmux comes with no games and no BIOS files. Use your own copies.\n";

}  // namespace

Library::~Library() { quit_ = true; if (thread_.joinable()) thread_.join(); if (fetcher_.joinable()) fetcher_.join(); }
void Library::scan() {
    if (looking_) return;
    if (thread_.joinable()) thread_.join();
    looking_ = true;
    thread_ = std::thread([this] { run(); });
}
std::string Library::pickHome(const std::string &titleRoot, const std::string &wanted) {
    for (const std::string &h : { wanted, titleRoot + "/veyamux" }) {      // (some consoles hide /data from titles, or let them only read it)
        const std::string test = h + "/.write";
        if (!make(h)) continue;
        if (FILE *f = std::fopen(test.c_str(), "w")) { std::fclose(f); std::remove(test.c_str()); return h; }
    }
    return titleRoot;
}
std::vector<RetroSystem> Library::list() { std::lock_guard l(m_); return systems_; }
std::vector<RetroCoreFile> Library::cores() { std::lock_guard l(m_); return cores_; }

void Library::run() {
    // where people's files are: the console's own folder, and drives
    std::vector<std::string> at = roots;
    if (at.empty()) {
        at.push_back("/data/veyamux");
        for (int i = 0; i < 8; ++i) at.push_back("/mnt/usb" + std::to_string(i) + "/veyamux");
        for (int i = 0; i < 2; ++i) at.push_back("/mnt/ext" + std::to_string(i) + "/veyamux");
    }
    const std::string home = pickHome(titleRoot, at[0]);
    for (const char *f : { "", "/games", "/bios", "/cores", "/saves", "/states", "/options", "/temp", "/covers", "/lists" }) make(home + f);
    bring(titleRoot + "/system", home + "/bios");
    if (at[0] != home) at.insert(at.begin(), home);
    if (!exists(home + "/README.txt")) { if (FILE *f = std::fopen((home + "/README.txt").c_str(), "w")) { std::fputs(kReadme, f); std::fclose(f); chmod((home + "/README.txt").c_str(), 0666); } }
    at.erase(std::remove_if(at.begin(), at.end(), [](const std::string &r) { return !exists(r, true); }), at.end());

    // the cores: people's own win over those that come with VeyAmux
    std::vector<RetroCoreFile> cores;
    std::vector<std::string> places; for (const std::string &r : at) places.push_back(r + "/cores"); places.push_back(titleRoot + "/cores");
    for (const std::string &p : places) for (const Item &i : read(p)) {
        const size_t e = i.name.rfind("_libretro.so");
        if (i.folder || e == std::string::npos || e + 12 != i.name.size()) continue;
        const std::string n = i.name.substr(0, e);
        if (std::none_of(cores.begin(), cores.end(), [&](const RetroCoreFile &c) { return c.name == n; })) cores.push_back({ n, p + "/" + i.name, &p != &places.back() });
    }
    const auto core = [&](const std::string &n) -> const RetroCoreFile * { for (const RetroCoreFile &c : cores) if (c.name == n) return &c; return nullptr; };

    const std::map<std::string, titles::Arcade> arcade = titles::arcade(whole(home + "/covers/arcade.tsv"));
    std::vector<RetroSystem> all; std::set<std::string> known; std::vector<std::string> bioses;
    for (const System &s : systems()) {
        RetroSystem r; r.id = s.id; r.name = s.name; r.folder = home + "/games/" + s.id;
        if (std::string(s.files) != "=") make(r.folder);
        for (const std::string &n : split(s.cores, ',')) { known.insert(n); if (const RetroCoreFile *c = core(n)) r.cores.push_back(c->path); else r.wantedCores.push_back(n); }
        std::set<std::string> done;
        for (const std::string &root : at) for (const std::string &f : split(s.folders, ',')) {
            // (two names can be the same folder on a drive that does not tell a from A)
            struct stat st; const std::string p = root + "/games/" + f;
            if (stat(p.c_str(), &st) != 0) continue;
            if (!done.insert(std::to_string(st.st_dev) + ":" + std::to_string(st.st_ino)).second && st.st_ino) continue;
            games(p, s.files, !s.disc, r.games, bioses, 0);
        }
        if (("|" + std::string(s.files) + "|").find("|m3u|") != std::string::npos) oneOfDiscs(r.games, home + "/lists/" + s.id);
        if (std::string(s.files) == "=") { r.games.clear(); if (!r.cores.empty()) r.games.push_back({ r.name, r.cores[0], "", "" }); } else name(r, r.id == "arcade" ? arcade : std::map<std::string, titles::Arcade>{});
        all.push_back(std::move(r));
    }
    // BIOS files that lay among the games: the cores look for them in bios
    for (const std::string &f : bioses) {
        struct stat st; const std::string n = f.substr(f.rfind('/') + 1), e = extension(n), to = home + "/bios/" + n; if (e == "txt" || e == "md" || e == "pdf" || e == "nfo" || e == "png" || e == "jpg" || e == "xml" || stat(f.c_str(), &st) != 0 || st.st_size > (int64_t(64) << 20) || exists(to)) continue;
        if (put(to, whole(f))) logLine("retro: %s lay among the games: copied to bios", n.c_str());
    }
    for (size_t i = 0; i < systems().size(); ++i) {
        const System &s = systems()[i]; RetroSystem &r = all[i];
        const auto bios = [&](const char *list, std::string &text) {
            bool found = false, any = false;
            for (const std::string &f : split(list, '|')) { any = true; text += (text.empty() ? "" : ", ") + f; for (const std::string &root : at) found = found || find(root + "/bios", f); }
            return found || !any; };
        r.biosFound = bios(s.bios, r.bios); bios(s.optional, r.optional);
    }
    // cores nobody told VeyAmux about: the folder with the core's name holds their games, of any type
    for (const RetroCoreFile &c : cores) {
        if (known.count(c.name)) continue;
        RetroSystem r; r.id = c.name; r.name = c.name; r.folder = home + "/games/" + c.name; r.cores.push_back(c.path);
        make(r.folder); std::vector<std::string> none;
        for (const std::string &root : at) games(root + "/games/" + c.name, "", true, r.games, none, 0);
        name(r, {}); all.push_back(std::move(r));
    }
    for (RetroSystem &r : all) for (RetroFile &g : r.games) if (g.picture.empty() && !titles::collections(r.id).empty()) if (const std::string c = coverOf(home, r.id, g.path); exists(c)) g.picture = c;
    // with games first, then those that only lack games, then those that lack a core
    const auto order = [](const RetroSystem &r) { return !r.games.empty() ? 0 : !r.cores.empty() ? 1 : 2; };
    std::stable_sort(all.begin(), all.end(), [&](const RetroSystem &a, const RetroSystem &b) { return order(a) < order(b); });
    bool unnamed = false; for (const RetroSystem &r : all) unnamed = unnamed || (r.id == "arcade" && !r.games.empty() && arcade.empty());
    { std::lock_guard l(m_); systems_ = std::move(all); cores_ = std::move(cores); home_ = home; ++changes_; }
    ready_ = true; looking_ = false;
    if (unnamed && !arcadeAsked_ && begin()) fetcher_ = std::thread([this] { fetch(false, false); });
}

// ---- box art, and what the arcade games are called: libretro's (thumbnails.libretro.com, and the same files on GitHub), and FinalBurn Neo's own list

Library::Fetching Library::fetching() { std::lock_guard l(m_); return fetching_; }
bool Library::begin() {
    std::lock_guard l(m_); if (fetching_.busy || quit_) return false;
    fetching_ = {}; fetching_.busy = true; if (fetcher_.joinable()) fetcher_.join(); return true;      // (that one has said it is done: it holds nothing)
}
bool Library::covers(bool anew) { if (!ready_ || looking_ || !begin()) return false; fetcher_ = std::thread([this, anew] { fetch(anew, true); }); return true; }

void Library::fetch(bool anew, bool pictures) {
    net::Line line; const std::string home = this->home(), thumbs = outside("VEYAMUX_THUMBS", "https://thumbnails.libretro.com"), raw = outside("VEYAMUX_THUMBS_RAW", "https://raw.githubusercontent.com"), lists = outside("VEYAMUX_THUMBS_API", "https://api.github.com");
    const auto get = [&](const std::string &url, int seconds) { net::Request r; r.url = url; r.seconds = seconds; r.stop = &quit_; r.line = &line; r.headers = { "User-Agent: VeyAmux" }; return net::fetch(r); };
    if (const std::string table = home + "/covers/arcade.tsv"; !exists(table)) {
        bool any = false; { std::lock_guard l(m_); for (const RetroSystem &r : systems_) any = any || (r.id == "arcade" && !r.games.empty()); }
        if (any) {
            arcadeAsked_ = true; const net::Reply a = get(raw + "/libretro/FBNeo/master/dats/FinalBurn%20Neo%20(ClrMame%20Pro%20XML%2C%20Arcade%20only).dat", 180); const std::string t = a.ok() ? titles::arcadeTable(a.body) : ""; const auto names = titles::arcade(t);
            logLine("retro: the names of %zu arcade games (%d %s)", names.size(), a.status, a.error.c_str());
            if (!names.empty() && put(table, t)) { std::lock_guard l(m_); for (RetroSystem &r : systems_) if (r.id == "arcade") name(r, names); ++changes_; }
        }
    }
    struct Todo { std::string system, path, look; }; std::vector<Todo> todo; std::set<std::string> missing; int got = 0, answers = 0; std::string nowhere, unsure;       // unsure: the collection's list could not be had
    if (pictures) {
        const std::string file = home + "/covers/missing.txt"; if (anew) std::remove(file.c_str());
        { std::ifstream f(file); for (std::string l; std::getline(f, l);) missing.insert(l); }
        { std::lock_guard l(m_); for (const RetroSystem &r : systems_) if (!titles::collections(r.id).empty()) for (const RetroFile &g : r.games) if (g.picture.empty() && !missing.count(g.path)) todo.push_back({ r.id, g.path, g.look }); fetching_.of = int(todo.size()); }
        std::string of; std::vector<std::vector<std::string>> names; int silent = 0;
        for (const Todo &t : todo) {
            if (quit_ || silent >= 4) break;
            { std::lock_guard l(m_); ++fetching_.at; }
            const std::vector<std::string> sets = titles::collections(t.system); const std::string to = coverOf(home, t.system, t.path); bool here = false, heard = false; make(home + "/covers/" + t.system);
            if (of != t.system) { of = t.system; names.assign(sets.size(), {}); }
            // one file: from the thumbnail server, else from GitHub, where many are only the name of another one
            const auto take = [&](const std::string &set, const std::string &art) {
                std::string repo = set; std::replace(repo.begin(), repo.end(), ' ', '_');
                for (const std::string &base : { thumbs + "/" + net::escape(set), raw + "/libretro-thumbnails/" + net::escape(repo) + "/master" }) {
                    std::string file = art;
                    for (int hop = 0; hop < 3 && !quit_; ++hop) {
                        const net::Reply a = get(base + "/Named_Boxarts/" + net::escape(file) + ".png", 30); heard = heard || a.status; if (!a.ok()) break;
                        if (picture(a.body)) return put(to, a.body);
                        std::string link = a.body.substr(0, 600); while (!link.empty() && uint8_t(link.back()) <= ' ') link.pop_back();
                        if (link.size() < 5 || link.size() > 500 || link.compare(link.size() - 4, 4, ".png") != 0 || link.find('\n') != std::string::npos) break;
                        file = link.substr(link.rfind('/') + 1); file.resize(file.size() - 4);
                    }
                }
                return false; };
            // every name in a collection, kept for a week
            const auto known = [&](size_t i) -> const std::vector<std::string> & {
                std::vector<std::string> &n = names[i]; if (!n.empty()) return n;
                const std::string file = home + "/covers/" + titles::artFile(sets[i]) + ".txt"; struct stat st;
                if (stat(file.c_str(), &st) == 0 && std::time(nullptr) - st.st_mtime < 7 * 86400) { std::ifstream f(file); for (std::string l; std::getline(f, l);) n.push_back(l); if (!n.empty()) return n; }
                net::Reply a = get(thumbs + "/" + net::escape(sets[i]) + "/Named_Boxarts/", 90); if (a.ok()) n = titles::artNames(a.body);
                if (n.empty()) {
                    std::string repo = sets[i]; std::replace(repo.begin(), repo.end(), ' ', '_'); const std::string trees = lists + "/repos/libretro-thumbnails/" + net::escape(repo) + "/git/trees/"; a = get(trees + "master", 30);
                    if (const std::string sha = a.ok() ? titles::artTree(a.body) : ""; !sha.empty()) { a = get(trees + sha, 90); if (a.ok()) n = titles::artNames(a.body); }
                }
                std::string text; for (const std::string &l : n) text += l + '\n'; if (!n.empty()) put(file, text);
                if (n.empty()) n.push_back("");        // (not asked for again this time)
                return n; };
            for (size_t i = 0; i < sets.size() && !here; ++i) here = take(sets[i], titles::artFile(t.look));
            for (size_t i = 0; i < sets.size() && !here && heard; ++i) if (const std::string art = titles::artFor(t.look, known(i)); !art.empty() && art != titles::artFile(t.look)) here = take(sets[i], art);
            silent = heard ? 0 : silent + 1; answers += heard;
            if (!here) { if (heard && !quit_) (std::any_of(names.begin(), names.end(), [](const auto &n) { return !n.empty() && !n[0].empty(); }) ? nowhere : unsure) += t.path + '\n'; continue; }
            ++got; std::lock_guard l(m_); fetching_.got = got; ++changes_; for (RetroSystem &r : systems_) if (r.id == t.system) for (RetroFile &g : r.games) if (g.path == t.path) g.picture = to;
        }
        if (got) nowhere += unsure;
        if (!nowhere.empty()) { std::string all; for (const std::string &m : missing) all += m + '\n'; put(file, all + nowhere); }
        logLine("retro: box art for %d of %zu games%s", got, todo.size(), !todo.empty() && !answers ? ": the server does not answer" : "");
    }
    std::lock_guard l(m_); fetching_.busy = false; fetching_.over = pictures;
}

}  // namespace vey
