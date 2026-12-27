#include "services.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "ui_icons.h"

namespace vey {

const std::vector<Service> &remoteServices() {
    static const std::vector<Service> all = {
        { "PlayStation Remote Play", icon::svc_ps, "PPSA48766", "chiaki4ps5|chiaki*", "github.com/Valevixi/chiaki4ps5" },
        { "Moonlight", icon::svc_moonlight, "PPSA99002", "prosperolight|moonlight|moonlight ps5", "github.com/BlackBearRevived/ProsperoLight" },
        { "GeForce NOW", icon::svc_gfn, "PPSA99082", "opennow*|geforce now", "github.com/OpenCloudGaming/OpenNOW-PS5" },
        { "Xbox Cloud Gaming", icon::svc_xbox, "PPSA99810", "psbox cloud gaming*|psbox|xbox cloud gaming*", "github.com/RafaelNGP/psbox-cloud-gaming" },
    };
    return all;
}
const std::vector<Service> &streamServices() {
    static const std::vector<Service> all = {
        { "Netflix", icon::tv, "", "netflix", "" }, { "Prime Video", icon::tv, "", "prime video|amazon prime video", "" }, { "Disney+", icon::tv, "", "disney+", "" }, { "HBO Max", icon::tv, "", "hbo max|max", "" },
        { "YouTube", icon::play, "", "youtube", "" }, { "Plex", icon::tv, "", "plex", "" }, { "Apple TV", icon::tv, "", "apple tv|apple tv+", "" }, { "Twitch", icon::play, "", "twitch", "" },
        { "Crunchyroll", icon::tv, "", "crunchyroll", "" }, { "Spotify", icon::music, "", "spotify", "" }, { "VLC", icon::folder, "PPSA85300", "vlc", "github.com/ZiZc3/VLC" },
    };
    return all;
}

namespace {
bool fits(const Service &s, const Game &g) {
    if (s.id[0] && g.id == s.id) return true;
    std::string name;                                  // small letters, without what is not text (™, ®) and spaces at the ends
    for (const char c : g.name) if (uint8_t(c) < 0x80) name += char(std::tolower(uint8_t(c)));
    while (!name.empty() && name.back() == ' ') name.pop_back();
    name.erase(0, name.find_first_not_of(' '));
    for (const char *at = s.names; *at;) {
        const char *end = std::strchr(at, '|'); if (!end) end = at + std::strlen(at);
        const bool start = end > at && end[-1] == '*'; const std::string want(at, end - (start ? 1 : 0));
        if (start ? name.compare(0, want.size(), want) == 0 : name == want) return true;
        at = *end ? end + 1 : end;
    }
    return false;
}
}

bool isService(const Game &g) {
    if (g.app) return true;
    for (const auto *all : { &remoteServices(), &streamServices() }) for (const Service &s : *all) if (fits(s, g)) return true;
    return false;
}

std::vector<ServiceEntry> findServices(const std::vector<Game> &installed, bool streaming) {
    const std::vector<Service> &all = streaming ? streamServices() : remoteServices();
    std::vector<ServiceEntry> out, missing;
    for (const Service &s : all) {
        const auto g = std::find_if(installed.begin(), installed.end(), [&](const Game &x) { return fits(s, x); });
        if (g != installed.end()) out.push_back({ s.name, g->id, s.from, s.icon, g->icon }); else missing.push_back({ s.name, "", s.from, s.icon, 0 });
    }
    if (streaming) for (const Game &g : installed) {   // the console's other media apps
        const auto known = [&](const std::vector<Service> &list) { return std::any_of(list.begin(), list.end(), [&](const Service &s) { return fits(s, g); }); };
        if (g.app && !known(remoteServices()) && !known(all)) out.push_back({ g.name, g.id, "", icon::tv, g.icon });
    }
    out.insert(out.end(), missing.begin(), missing.end());
    return out;
}

}  // namespace vey
