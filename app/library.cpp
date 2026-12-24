#include "library.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "retro.h"

namespace vey {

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

// the games in a folder and the folders in it; the parts of a disc that its .cue or .m3u names are not games themselves
void games(const std::string &folder, const std::string &types, bool zips, std::vector<RetroFile> &out, int depth) {
    std::set<std::string> parts; std::vector<RetroFile> here;
    const std::vector<Item> items = read(folder);
    for (const Item &i : items) {
        if (i.folder) { const std::string n = lower(i.name); if (depth < 3 && n != "images" && n != "media" && n != "bios" && n != "saves") games(folder + "/" + i.name, types, zips, out, depth + 1); continue; }
        const std::string e = extension(i.name);
        if (e == "cue" || e == "m3u" || e == "toc" || e == "ccd") {
            if (e == "ccd") { const std::string s = lower(RetroPlayer::stem(i.name)); parts.insert(s + ".img"); parts.insert(s + ".sub"); parts.insert(s + ".bin"); }
            std::ifstream f(folder + "/" + i.name);
            int lines = 0;
            for (std::string l; std::getline(f, l) && ++lines < 2000;) {
                while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
                if (e == "m3u") { if (!l.empty() && l[0] != '#') { const size_t s = l.find_last_of("/\\"); parts.insert(lower(s == std::string::npos ? l : l.substr(s + 1))); } }
                else if (const size_t a = l.find('"'), b = l.rfind('"'); a != std::string::npos && b > a) parts.insert(lower(l.substr(a + 1, b - a - 1)));
            }
        }
        if (("|" + types + "|").find("|" + e + "|") == std::string::npos && !(zips && e == "zip")) continue;
        RetroFile g{ RetroPlayer::stem(i.name), folder + "/" + i.name, "" };
        here.push_back(g);
    }
    for (RetroFile &g : here) {
        const std::string file = g.path.substr(folder.size() + 1);
        if (parts.count(lower(file))) continue;
        for (const char *place : { "/", "/images/", "/media/" }) for (const char *type : { ".png", ".jpg", ".jpeg", "-image.png", "-image.jpg" })
            if (g.picture.empty() && exists(folder + place + g.name + type)) g.picture = folder + place + g.name + type;
        out.push_back(g);
    }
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

const char *const kReadme =
    "VeyAmux for PS5 - your own files go here\n\n"
    "games/<system>/   your games, for example games/snes/My Game.sfc (a .zip is fine; games on a disc: .chd, or .cue with its .bin files)\n"
    "bios/             BIOS files, with exactly the names VeyAmux shows on the Retro games page\n"
    "cores/            your own libretro cores, built for the PS5: NAME_libretro.so\n"
    "                  A core VeyAmux does not know: put its games in games/NAME/ and it appears as a system of its own.\n"
    "options/          the settings of every core that has run, as text you can change\n"
    "saves/ states/    what the games have saved, and where you left them\n"
    "veyamux.log       what happened last time: send it when something does not work\n\n"
    "The same folders work on a USB drive, in a folder named veyamux.\n"
    "VeyAmux comes with no games and no BIOS files. Use your own copies.\n";

}  // namespace

Library::~Library() { if (thread_.joinable()) thread_.join(); }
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
    for (const char *f : { "", "/games", "/bios", "/cores", "/saves", "/states", "/options", "/temp" }) make(home + f);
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

    std::vector<RetroSystem> all; std::set<std::string> known;
    for (const System &s : systems()) {
        RetroSystem r; r.id = s.id; r.name = s.name; r.folder = home + "/games/" + s.id;
        if (std::string(s.files) != "=") make(r.folder);
        for (const std::string &n : split(s.cores, ',')) { known.insert(n); if (const RetroCoreFile *c = core(n)) r.cores.push_back(c->path); else r.wantedCores.push_back(n); }
        const auto bios = [&](const char *list, std::string &text) {
            bool found = false, any = false;
            for (const std::string &f : split(list, '|')) { any = true; text += (text.empty() ? "" : ", ") + f; for (const std::string &root : at) found = found || find(root + "/bios", f); }
            return found || !any; };
        r.biosFound = bios(s.bios, r.bios); bios(s.optional, r.optional);
        std::set<std::string> done;
        for (const std::string &root : at) for (const std::string &f : split(s.folders, ',')) {
            // (two names can be the same folder on a drive that does not tell a from A)
            struct stat st; const std::string p = root + "/games/" + f;
            if (stat(p.c_str(), &st) != 0) continue;
            if (!done.insert(std::to_string(st.st_dev) + ":" + std::to_string(st.st_ino)).second && st.st_ino) continue;
            games(p, s.files, !s.disc, r.games, 0);
        }
        if (std::string(s.files) == "=") { r.games.clear(); if (!r.cores.empty()) r.games.push_back({ r.name, r.cores[0], "" }); }
        all.push_back(std::move(r));
    }
    // cores nobody told VeyAmux about: the folder with the core's name holds their games, of any type
    for (const RetroCoreFile &c : cores) {
        if (known.count(c.name)) continue;
        RetroSystem r; r.id = c.name; r.name = c.name; r.folder = home + "/games/" + c.name; r.cores.push_back(c.path);
        make(r.folder);
        for (const std::string &root : at) for (const Item &i : read(root + "/games/" + c.name)) if (!i.folder && !(extension(i.name) == "png" || extension(i.name) == "jpg" || extension(i.name) == "txt")) r.games.push_back({ RetroPlayer::stem(i.name), root + "/games/" + c.name + "/" + i.name, "" });
        all.push_back(std::move(r));
    }
    for (RetroSystem &r : all) std::sort(r.games.begin(), r.games.end(), [](const RetroFile &a, const RetroFile &b) { return lower(a.name) < lower(b.name); });
    // with games first, then those that only lack games, then those that lack a core
    const auto order = [](const RetroSystem &r) { return !r.games.empty() ? 0 : !r.cores.empty() ? 1 : 2; };
    std::stable_sort(all.begin(), all.end(), [&](const RetroSystem &a, const RetroSystem &b) { return order(a) < order(b); });
    { std::lock_guard l(m_); systems_ = std::move(all); cores_ = std::move(cores); home_ = home; }
    ready_ = true; looking_ = false;
}

}  // namespace vey
