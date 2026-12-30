// Films of one's own: in VeyAmux' own folder on the console, or on a USB drive. What is there, where one was in each of them, and the subtitles beside it.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace vey {
class FilmFiles {
public:
    struct Item { std::string path, title, sub, picture; bool folder = false, episode = false, played = false; double at = 0, duration = 0; };
    static std::vector<std::string> usual(const std::string &home);        // where they are looked for
    void open(const std::string &keep, std::vector<std::string> places);  // keep: the file that knows how far one is
    std::vector<Item> places() const;                                     // the places that are there
    std::vector<Item> list(const std::string &folder) const;
    std::vector<Item> begun() const;                                      // what one is in the middle of, the last first
    void seen(const std::string &path, double at, double duration, bool end);        // end: write it down now
    static std::vector<std::pair<std::string, std::string>> subtitles(const std::string &film);     // a name, and the text
    static bool isFilm(const std::string &name);
private:
    struct Place { double at = 0, duration = 0; bool played = false; long long when = 0; };
    void fill(Item &i) const; void write() const;
    std::string keep_; std::vector<std::string> places_; std::map<std::string, Place> known_;
};
}  // namespace vey
