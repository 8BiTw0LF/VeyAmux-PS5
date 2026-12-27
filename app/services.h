// The services behind Remote Play and Streaming. Each one is an app that is installed on the console: the official one from PlayStation Store,
// or an open source one made for the PS5. VeyAmux finds it by its title id or its name and opens it; it brings none of them along, and says
// where one that is missing comes from. Moonlight, Jellyfin and Plex are a part of VeyAmux. Services that need DRM are left out: a homebrew title cannot play them.
#pragma once
#include <string>
#include <vector>

#include "games.h"

namespace vey {

struct Service {
    const char *name; uint32_t icon;
    const char *id;                                    // its title id ("": known by its name)
    const char *names;                                 // its names in small letters, '|' between them; whole names, or with a * the start of one
    const char *from;                                  // "": PlayStation Store; "own": a part of VeyAmux
};
struct ServiceEntry { std::string name, id, from; uint32_t icon = 0, picture = 0; bool own() const { return from == "own"; } };   // id: the installed title ("": not installed)

const std::vector<Service> &remoteServices();
const std::vector<Service> &streamServices();
bool isService(const Game &g);                         // it belongs on one of those pages, not among the games
std::vector<ServiceEntry> findServices(const std::vector<Game> &installed, bool streaming);   // the installed ones first

}  // namespace vey
