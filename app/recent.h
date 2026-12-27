// What was played last, whatever kind of game it was: the start page shows the newest five. Kept in a small text file; no Vulkan, nothing of the console.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "games.h"

namespace vey {

struct Played {
    enum Kind { Console, Retro, Pc, Xbox, Gfn, Kinds } kind = Console;
    std::string id, place, name, picture;              // id: the title, the game's file, or the service's own; place: the retro system or the PC; picture: a file ("": none)
    int64_t when = 0;                                  // seconds since 1970
    bool operator==(const Played &o) const { return kind == o.kind && id == o.id && place == o.place; }
};

class Recent {
public:
    static constexpr size_t kShown = 5;
    void open(const std::string &file);
    void add(Played p);                                // now, unless it says when
    // the newest, with what the console knows of its own games (their names, when their saves were written); games that are gone are left out
    std::vector<Played> newest(const std::vector<Game> &installed, bool installedKnown) const;
    static std::vector<Played> read(const std::string &text); static std::string write(const std::vector<Played> &all);

private:
    std::string file_; std::vector<Played> all_;
};

}  // namespace vey
