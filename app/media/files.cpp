#include "files.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <set>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../external/tinygltf/json.hpp"
#include "../retro.h"

namespace vey {

namespace {
using J = nlohmann::json;
constexpr size_t kKnown = 2000, kSubtitle = 16u << 20;
std::string small(std::string s) { for (char &c : s) c = char(std::tolower(uint8_t(c))); return s; }
std::string nameOf(const std::string &path) { return path.substr(path.rfind('/') + 1); }
std::string stemOf(const std::string &name) { const size_t d = name.rfind('.'); return d == std::string::npos || !d ? name : name.substr(0, d); }
std::string endOf(const std::string &name) { const size_t d = name.rfind('.'); return d == std::string::npos ? "" : small(name.substr(d + 1)); }
// as people count: 2 before 10
bool before(const std::string &a, const std::string &b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::isdigit(uint8_t(a[i])) && std::isdigit(uint8_t(b[j]))) {
            while (i < a.size() && a[i] == '0') ++i;
            while (j < b.size() && b[j] == '0') ++j;
            size_t m = i, n = j; while (m < a.size() && std::isdigit(uint8_t(a[m]))) ++m; while (n < b.size() && std::isdigit(uint8_t(b[n]))) ++n;
            if (m - i != n - j) return m - i < n - j;
            if (const int c = a.compare(i, m - i, b, j, n - j)) return c < 0;
            i = m; j = n; continue;
        }
        const int x = std::tolower(uint8_t(a[i])), y = std::tolower(uint8_t(b[j])); if (x != y) return x < y;
        ++i; ++j;
    }
    return a.size() - i < b.size() - j;
}
// "S01E02" or "1x02" somewhere in it: the one after it follows by itself
bool isEpisode(const std::string &s) {
    const auto digit = [&](size_t i) { return i < s.size() && std::isdigit(uint8_t(s[i])); };
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = char(std::tolower(uint8_t(s[i]))); size_t k = i + 1;
        if (c == 's' && (!i || !std::isalnum(uint8_t(s[i - 1]))) && digit(k)) { while (digit(k)) ++k; if (k < s.size() && std::tolower(uint8_t(s[k])) == 'e' && digit(k + 1)) return true; }
        if (digit(i) && (!i || !std::isalnum(uint8_t(s[i - 1])))) { while (digit(k)) ++k; if (k - i < 3 && k < s.size() && std::tolower(uint8_t(s[k])) == 'x' && digit(k + 1) && digit(k + 2) && !digit(k + 3)) return true; }
    }
    return false;
}
std::vector<std::string> inside(const std::string &folder) {
    std::vector<std::string> n; if (DIR *d = opendir(folder.c_str())) { while (const dirent *e = readdir(d)) if (e->d_name[0] != '.' && e->d_name[0] != '$') n.push_back(e->d_name); closedir(d); }
    return n;
}
std::string pictureOf(const std::string &folder, const std::set<std::string> &there, const std::vector<std::string> &names) { for (const std::string &n : names) for (const char *e : { ".jpg", ".png", ".jpeg", ".webp" }) if (there.count(n + e)) return folder + "/" + n + e; return {}; }
std::string sizeOf(double bytes) { char t[32]; if (bytes >= 1e9) std::snprintf(t, sizeof(t), "%.1f GB", bytes / 1e9); else std::snprintf(t, sizeof(t), "%.0f MB", std::max(1., bytes / 1e6)); return t; }
bool isUtf8(const std::string &s) {
    for (size_t i = 0; i < s.size();) { const uint8_t c = uint8_t(s[i]); const size_t n = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : c >> 3 == 30 ? 4 : 0; if (!n || i + n > s.size()) return false; for (size_t k = 1; k < n; ++k) if (uint8_t(s[i + k]) >> 6 != 2) return false; i += n; }
    return true;
}
}  // namespace

bool FilmFiles::isFilm(const std::string &name) { static const std::set<std::string> all{ "mkv", "mp4", "m4v", "avi", "mov", "ts", "m2ts", "mts", "webm", "wmv", "mpg", "mpeg", "flv", "vob", "ogv", "3gp" }; return all.count(endOf(name)) != 0; }

std::vector<std::string> FilmFiles::usual(const std::string &home) { std::vector<std::string> p{ home + "/films" }; for (const char *kind : { "usb", "ext" }) for (int i = 0; i < 8; ++i) p.push_back("/mnt/" + std::string(kind) + std::to_string(i)); return p; }

void FilmFiles::open(const std::string &keep, std::vector<std::string> places) {
    places_ = std::move(places); if (keep_ == keep) return;
    keep_ = keep; known_.clear(); std::ifstream f(keep_); const J j = J::parse(f, nullptr, false); if (!j.is_object()) return;
    for (const auto &[path, v] : j.items()) if (v.is_array() && v.size() == 4 && v[0].is_number() && v[1].is_number() && v[2].is_boolean() && v[3].is_number_integer()) known_[path] = { v[0].get<double>(), v[1].get<double>(), v[2].get<bool>(), v[3].get<long long>() };
}
void FilmFiles::write() const {
    J j = J::object(); for (const auto &[path, p] : known_) j[path] = J::array({ p.at, p.duration, p.played, p.when });
    const std::string part = keep_ + ".new"; { std::ofstream f(part); f << j.dump(1, ' ', false, J::error_handler_t::replace); if (!f.flush()) { logLine("films: where you are could not be kept"); return; } }
    std::rename(part.c_str(), keep_.c_str());
}
void FilmFiles::fill(Item &i) const { if (const auto k = known_.find(i.path); k != known_.end()) { i.played = k->second.played; i.at = k->second.at; i.duration = k->second.duration; } }

std::vector<FilmFiles::Item> FilmFiles::places() const {
    std::vector<Item> out; int drive = 0;
    for (size_t k = 0; k < places_.size(); ++k) { const std::string &p = places_[k]; const std::vector<std::string> n = inside(p); if (k && n.empty()) continue; Item i; i.path = p; i.folder = true; i.title = k ? "USB " + std::to_string(++drive) : "VeyAmux"; i.sub = p; out.push_back(i); }
    return out;
}
std::vector<FilmFiles::Item> FilmFiles::list(const std::string &folder) const {
    std::vector<Item> folders, films; const std::vector<std::string> all = inside(folder); const std::set<std::string> there(all.begin(), all.end());
    for (const std::string &n : all) {
        Item i; i.path = folder + "/" + n; struct stat s{}; if (stat(i.path.c_str(), &s) != 0) continue;
        if (S_ISDIR(s.st_mode)) {
            if (n == "System Volume Information" || n == "lost+found") continue;
            const std::vector<std::string> in = inside(i.path); i.folder = true; i.title = n; i.picture = pictureOf(i.path, { in.begin(), in.end() }, { "poster", "folder", "cover", "Poster", "Folder", "Cover" }); folders.push_back(i);
        } else if (S_ISREG(s.st_mode) && isFilm(n)) { i.title = stemOf(n); i.sub = sizeOf(double(s.st_size)); i.episode = isEpisode(i.title); i.picture = pictureOf(folder, there, { i.title, i.title + "-poster", i.title + "-thumb" }); fill(i); films.push_back(i); }
    }
    const auto order = [](const Item &a, const Item &b) { return before(a.title, b.title); }; std::sort(folders.begin(), folders.end(), order); std::sort(films.begin(), films.end(), order);
    folders.insert(folders.end(), films.begin(), films.end()); return folders;
}
std::vector<FilmFiles::Item> FilmFiles::begun() const {
    std::vector<std::pair<long long, std::string>> last; for (const auto &[path, p] : known_) if (p.at > 5 && !p.played) last.push_back({ p.when, path });
    std::sort(last.rbegin(), last.rend()); std::vector<Item> out;
    for (const auto &[when, path] : last) { struct stat s{}; if (out.size() >= 40) break; if (stat(path.c_str(), &s) != 0) continue; const std::string dir = path.substr(0, path.rfind('/')); for (const Item &i : list(dir)) if (i.path == path) out.push_back(i); }
    return out;
}
void FilmFiles::seen(const std::string &path, double at, double duration, bool end) {
    Place &p = known_[path]; const bool all = duration > 0 && at > duration * .92; p = { all ? 0 : at, duration, all || (p.played && at < 5), static_cast<long long>(std::time(nullptr)) };
    while (known_.size() > kKnown) known_.erase(std::min_element(known_.begin(), known_.end(), [](const auto &a, const auto &b) { return a.second.when < b.second.when; }));
    if (end) write();
}
std::vector<std::pair<std::string, std::string>> FilmFiles::subtitles(const std::string &film) {
    const std::string dir = film.substr(0, film.rfind('/')), stem = stemOf(nameOf(film)); std::vector<std::string> names = inside(dir); std::sort(names.begin(), names.end(), before); std::vector<std::pair<std::string, std::string>> out;
    for (const std::string &n : names) {
        const std::string e = endOf(n), s = stemOf(n); if ((e != "srt" && e != "ass" && e != "ssa" && e != "vtt") || s.compare(0, stem.size(), stem) != 0 || (s.size() > stem.size() && std::isalnum(uint8_t(s[stem.size()])))) continue;
        std::ifstream f(dir + "/" + n, std::ios::binary); std::string t{ std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() }; if (t.empty() || t.size() > kSubtitle) continue;
        if (!isUtf8(t)) { std::string u; for (const char c : t) if (uint8_t(c) < 0x80) u += c; else { u += char(0xc0 | uint8_t(c) >> 6); u += char(0x80 | (uint8_t(c) & 63)); } t = u; }         // (an old file: letters of Western Europe)
        std::string name = s.substr(stem.size()); name.erase(0, name.find_first_not_of(" ._-") == std::string::npos ? name.size() : name.find_first_not_of(" ._-")); out.push_back({ name, t });
    }
    return out;
}

}  // namespace vey
