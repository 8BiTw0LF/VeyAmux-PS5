#include "titles.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "../external/tinygltf/json.hpp"

namespace vey::titles {
namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || uint8_t(c) >= 0x80; }
std::string lower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
std::string trim(const std::string &s) { const size_t a = s.find_first_not_of(" \t"); return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t") - a + 1); }
bool begins(const std::string &s, const char *with) { return s.compare(0, std::strlen(with), with) == 0; }
bool ends(const std::string &s, const std::string &with) { return s.size() >= with.size() && s.compare(s.size() - with.size(), with.size(), with) == 0; }
std::string stemOf(const std::string &file) { const size_t s = file.rfind('/'); std::string n = s == std::string::npos ? file : file.substr(s + 1); const size_t d = n.rfind('.'); if (d != std::string::npos && d) n.resize(d); return n; }

// "*": anything; "#": one or more digits; "?": one digit or none
bool like(const char *p, const char *s) {
    for (; *p; ++p, ++s) {
        if (*p == '*') { for (;; ++s) { if (like(p + 1, s)) return true; if (!*s) return false; } }
        if (*p == '#') { if (!digit(*s)) return false; while (digit(s[1])) ++s; continue; }
        if (*p == '?') { if (!digit(*s)) --s; continue; }
        if (*p != *s) return false;
    }
    return !*s;
}
const char *const kNoGames[] = {
    "syscard#", "syscard#u", "syscard#j", "syscard", "gecard", "gexpress", "sgb?", "sgb? *", "sgb?.*", "sgb?(*", "sgb?-*", "super game boy*", "game genie*", "gamegenie*", "disksys*", "lynxboot", "scph#*", "ps1_rom",
    "mpr-#*", "sega_101", "kick#*", "firmware*", "dmg_boot", "cgb_boot", "*_bios", "*(bios)*", "bios_cd_*", "segacd_*bios*", "sega cd bios*", "dc_boot", "dc_flash", "dc_nvmem", "naomi?", "naomigd", "awbios", "airlbios", "f355bios",
    "f355dlx", "hod2bios", "segasp", "hikaru", "triforce", "ipl", "64dd_ipl*", "64ddipl*", "ppge_atlas", "neogeo", "neocdz", "pgm", "skns", "isgsm", "decocass", "cchip", "nmk004", "ym2608", "qsound", "bubsys", "midssio",
    "namcoc#", "stvbios", "cpzn1", "cpzn2", "tps", "taitofx1", "hng64", "konamigx", "kn46", "megaplay", "megatech", "playch10", "nss", "coleco", "msx", "spec128", "spectrum", "fdsbios", "channelf", "segacd", "cps3",
    "neocd_*", "uni-bioscd", "7800 bios*",
};

// without "(USA)", "[!]"
std::string untagged(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '(' || s[i] == '[') { if (const size_t e = s.find_first_of(")]", i); e != std::string::npos) { while (!o.empty() && o.back() == ' ') o.pop_back(); i = e; continue; } }
        o += s[i];
    }
    return trim(o);
}
// what two names of the same game have in common
std::string key(const std::string &stem) {
    std::string t = lower(display(stem)), k; for (const char *a : { "the ", "a ", "an " }) if (begins(t, a)) { t.erase(0, std::strlen(a)); break; }
    static const char *const plain = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo/ouuuuypy";      // U+00C0..U+00FF
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == '&') k += "and";
        else if (uint8_t(t[i]) == 0xc3 && i + 1 < t.size() && uint8_t(t[i + 1]) >= 0x80 && uint8_t(t[i + 1]) < 0xc0) { const char c = plain[uint8_t(t[++i]) - 0x80]; if (letter(c)) k += c; }
        else if (letter(t[i]) || digit(t[i])) k += t[i];
    }
    return k;
}
std::vector<std::string> regions(const std::string &stem) {
    std::vector<std::string> o;
    for (size_t a = 0; (a = stem.find('(', a)) != std::string::npos;) {
        const size_t e = stem.find(')', a); if (e == std::string::npos) break;
        for (size_t b = a + 1; b < e;) { const size_t c = std::min(stem.find(',', b), e); o.push_back(lower(trim(stem.substr(b, c - b)))); b = c + 1; }
        a = e;
    }
    return o;
}
std::string plain(std::string s) { for (const auto &[from, to] : { std::pair{ "&apos;", "'" }, { "&#39;", "'" }, { "&#x27;", "'" }, { "&quot;", "\"" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&amp;", "&" } }) for (size_t p = 0; (p = s.find(from, p)) != std::string::npos; ++p) s.replace(p, std::strlen(from), to); return s; }
std::string unescape(const std::string &s) {
    const auto hex = [](char c) { return digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    std::string o; for (size_t i = 0; i < s.size(); ++i) if (s[i] == '%' && i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) { o += char(hex(s[i + 1]) << 4 | hex(s[i + 2])); i += 2; } else o += s[i];
    return o;
}

}  // namespace

bool bios(const std::string &file) {
    const std::string s = lower(stemOf(file));
    if (s.find("[bios]") != std::string::npos || s == "bios" || ends(s, " bios")) return true;
    if (begins(s, "bios") && s.size() > 4 && !letter(s[4])) return true;       // bios_E, bios-u, bios (Japan)
    return std::any_of(std::begin(kNoGames), std::end(kNoGames), [&](const char *n) { return like(n, s.c_str()); });
}
bool biosFolder(const std::string &folder) { const std::string f = lower(folder); return f == "bios" || f == "bioses" || f == "firmware"; }

std::string display(const std::string &stem) {
    std::string t = untagged(stem);
    if (const size_t c = t.find(", "); c != std::string::npos) for (const char *a : { "The", "A", "An", "Die", "Der", "Das", "Le", "La", "Les", "El", "Los" }) {
        const size_t e = c + 2 + std::strlen(a);
        if (t.compare(c + 2, std::strlen(a), a) == 0 && (e == t.size() || t.compare(e, 3, " - ") == 0)) { t = std::string(a) + " " + t.substr(0, c) + t.substr(e); break; }
    }
    return t.empty() ? stem : t;
}

int disc(const std::string &stem, std::string &rest) {
    const std::string s = lower(stem);
    for (size_t a = 0; a < s.size(); ++a) {
        if (s[a] != '(' && s[a] != '[') continue;
        size_t p = a + 1; while (s[p] == ' ') ++p;
        if (s.compare(p, 4, "disc") == 0 || s.compare(p, 4, "disk") == 0) p += 4; else if (s.compare(p, 2, "cd") == 0) p += 2; else continue;
        while (s[p] == ' ') ++p;
        int n = 0, digits = 0; while (digit(s[p]) && digits < 3) { n = n * 10 + s[p++] - '0'; ++digits; }
        if (!digits) continue;
        while (s[p] == ' ') ++p;
        if (s.compare(p, 2, "of") == 0) { p += 2; while (s[p] == ' ' || digit(s[p])) ++p; }
        if (s[p] != ')' && s[p] != ']') continue;
        rest = trim(trim(stem.substr(0, a)) + stem.substr(p + 1)); return n;
    }
    return 0;
}

std::vector<std::string> collections(const std::string &system) {
    static const std::map<std::string, std::vector<std::string>> all = {
        { "nes", { "Nintendo - Nintendo Entertainment System" } }, { "fds", { "Nintendo - Family Computer Disk System" } }, { "snes", { "Nintendo - Super Nintendo Entertainment System" } },
        { "gb", { "Nintendo - Game Boy" } }, { "gbc", { "Nintendo - Game Boy Color", "Nintendo - Game Boy" } }, { "gba", { "Nintendo - Game Boy Advance" } }, { "n64", { "Nintendo - Nintendo 64" } }, { "nds", { "Nintendo - Nintendo DS" } },
        { "vb", { "Nintendo - Virtual Boy" } }, { "psp", { "Sony - PlayStation Portable" } }, { "gameandwatch", { "Handheld Electronic Game" } }, { "pokemini", { "Nintendo - Pokemon Mini" } }, { "megadrive", { "Sega - Mega Drive - Genesis" } },
        { "mastersystem", { "Sega - Master System - Mark III" } }, { "gamegear", { "Sega - Game Gear" } }, { "sg1000", { "Sega - SG-1000" } }, { "megacd", { "Sega - Mega-CD - Sega CD" } }, { "32x", { "Sega - 32X" } }, { "saturn", { "Sega - Saturn" } },
        { "dreamcast", { "Sega - Dreamcast" } }, { "psx", { "Sony - PlayStation" } }, { "pcengine", { "NEC - PC Engine - TurboGrafx 16" } }, { "pcenginecd", { "NEC - PC Engine CD - TurboGrafx-CD" } }, { "supergrafx", { "NEC - PC Engine SuperGrafx" } },
        { "pcfx", { "NEC - PC-FX" } }, { "neogeocd", { "SNK - Neo Geo CD" } }, { "ngp", { "SNK - Neo Geo Pocket Color", "SNK - Neo Geo Pocket" } }, { "arcade", { "FBNeo - Arcade Games", "MAME" } },
        { "wonderswan", { "Bandai - WonderSwan Color", "Bandai - WonderSwan" } }, { "supervision", { "Watara - Supervision" } }, { "atari2600", { "Atari - 2600" } }, { "atari5200", { "Atari - 5200" } }, { "atari7800", { "Atari - 7800" } },
        { "atarilynx", { "Atari - Lynx" } }, { "atarijaguar", { "Atari - Jaguar" } }, { "atari800", { "Atari - 8-bit" } }, { "coleco", { "Coleco - ColecoVision" } }, { "intellivision", { "Mattel - Intellivision" } }, { "vectrex", { "GCE - Vectrex" } },
        { "odyssey2", { "Magnavox - Odyssey2" } }, { "c64", { "Commodore - 64" } }, { "amiga", { "Commodore - Amiga" } }, { "zxspectrum", { "Sinclair - ZX Spectrum" } }, { "amstradcpc", { "Amstrad - CPC" } }, { "msx", { "Microsoft - MSX", "Microsoft - MSX2" } },
        { "x1", { "Sharp - X1" } }, { "pc98", { "NEC - PC-98" } }, { "dos", { "DOS" } }, { "3do", { "The 3DO Company - 3DO" } }, { "doom", { "DOOM" } }, { "quake", { "Quake" } },
    };
    const auto i = all.find(system); return i == all.end() ? std::vector<std::string>{} : i->second;
}
std::string artFile(const std::string &name) { std::string n = name; for (char &c : n) if (std::strchr("&*/:`<>?\\|\"", c)) c = '_'; return n; }
std::string artFor(const std::string &stem, const std::vector<std::string> &names) {
    const std::string exact = artFile(stem), want = key(stem); if (std::find(names.begin(), names.end(), exact) != names.end()) return exact;
    if (want.empty()) return "";
    const std::vector<std::string> mine = regions(stem); std::string best; int most = -1000;
    for (const std::string &n : names) {
        if (key(n) != want) continue;
        const std::vector<std::string> r = regions(n); const auto has = [&](const char *x) { return std::find(r.begin(), r.end(), x) != r.end(); };
        int score = has("usa") ? 3 : has("world") ? 2 : has("europe") ? 1 : 0;
        for (const std::string &x : mine) if (has(x.c_str())) score += 10;
        for (const std::string &x : r) if (begins(x, "beta") || begins(x, "proto") || begins(x, "sample") || x.find("hack") != std::string::npos) score -= 5;      // the plain release comes before these
        if (score > most || (score == most && n.size() < best.size())) { best = n; most = score; }
    }
    return best;
}
std::vector<std::string> artNames(const std::string &answer) {
    std::vector<std::string> o;
    if (!answer.empty() && answer[0] == '{') {
        const nlohmann::json j = nlohmann::json::parse(answer, nullptr, false); if (!j.is_object() || !j.count("tree") || !j["tree"].is_array()) return o;
        for (const auto &f : j["tree"]) if (f.is_object() && f.count("path") && f["path"].is_string()) if (const std::string p = f["path"]; ends(p, ".png")) o.push_back(p.substr(0, p.size() - 4));
        return o;
    }
    for (size_t a = 0; (a = answer.find("href=\"", a)) != std::string::npos;) {
        a += 6; const size_t e = answer.find('"', a); if (e == std::string::npos) break;
        const std::string n = answer.substr(a, e - a); if (ends(n, ".png") && n.find_first_of("/?") == std::string::npos) o.push_back(plain(unescape(n.substr(0, n.size() - 4))));
        a = e;
    }
    return o;
}

std::string artTree(const std::string &answer) {
    const nlohmann::json j = nlohmann::json::parse(answer, nullptr, false); if (!j.is_object() || !j.count("tree") || !j["tree"].is_array()) return "";
    for (const auto &f : j["tree"]) if (f.is_object() && f.count("path") && f["path"] == "Named_Boxarts" && f.count("sha") && f["sha"].is_string()) return f["sha"];
    return "";
}

std::map<std::string, Arcade> arcade(const std::string &table) {
    std::map<std::string, Arcade> o;
    for (size_t a = 0; a < table.size();) {
        const size_t e = std::min(table.find('\n', a), table.size()), t = table.find('\t', a), u = t < e ? table.find('\t', t + 1) : e;
        if (t < e) o[table.substr(a, t - a)] = { table.substr(t + 1, std::min(u, e) - t - 1), u < e && table[u + 1] == 'b' };
        a = e + 1;
    }
    return o;
}
std::string arcadeTable(const std::string &dat) {
    std::string o;
    for (size_t a = 0; (a = dat.find("<game ", a)) != std::string::npos;) {
        const size_t head = dat.find('>', a), end = dat.find("</game>", a); if (head == std::string::npos) break;
        const std::string about = dat.substr(a, head - a); const size_t n = about.find(" name=\""), q = n == std::string::npos ? n : about.find('"', n + 7); a = head; if (q == std::string::npos) continue;
        const size_t d = dat.find("<description>", head), f = dat.find("</description>", head);
        if (d == std::string::npos || f == std::string::npos || d > end) continue;
        std::string title = plain(dat.substr(d + 13, f - d - 13)); for (char &c : title) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        o += about.substr(n + 7, q - n - 7) + '\t' + title + '\t' + (about.find("isbios=\"yes\"") != std::string::npos || about.find("isdevice=\"yes\"") != std::string::npos ? "b" : "") + '\n';
    }
    return o;
}

}  // namespace vey::titles
