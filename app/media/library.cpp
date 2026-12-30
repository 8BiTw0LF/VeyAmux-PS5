#include "library.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../external/tinygltf/json.hpp"
#include "../retro.h"

namespace vey {

namespace {
using J = nlohmann::json;
constexpr const char *kVersion = "0.3.1";
J parse(const std::string &s) { return J::parse(s, nullptr, false); }
const J &at(const J &j, const char *key) { static const J none; if (!j.is_object()) return none; const auto i = j.find(key); return i == j.end() ? none : *i; }
bool has(const J &j, const char *key) { return j.is_object() && j.find(key) != j.end(); }
const J &first(const J &j) { static const J none; return j.is_array() && !j.empty() ? j[0] : none; }
std::string text(const J &j, const char *key) { const J &v = at(j, key); return v.is_string() ? v.get<std::string>() : v.is_number_integer() ? std::to_string(v.get<long long>()) : ""; }
double number(const J &j, const char *key, double other = 0) { const J &v = at(j, key); return v.is_number() ? v.get<double>() : other; }
bool truth(const J &j, const char *key, bool other = false) { const J &v = at(j, key); return v.is_boolean() ? v.get<bool>() : other; }
std::string hash(const std::string &s) { uint64_t h = 14695981039346656037ull; for (const char c : s) h = (h ^ uint8_t(c)) * 1099511628211ull; char t[17]; std::snprintf(t, sizeof(t), "%016llx", static_cast<unsigned long long>(h)); return t; }
std::string minutes(double seconds) { const int m = int(seconds / 60 + .5); return m < 60 ? std::to_string(m) + " min" : std::to_string(m / 60) + " h " + std::to_string(m % 60) + " min"; }
std::string randomId() { std::ifstream f("/dev/urandom", std::ios::binary); uint64_t v[2] = { uint64_t(std::chrono::system_clock::now().time_since_epoch().count()), uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) * 0x9E3779B97F4A7C15ull }; uint64_t r[2]; if (f.read(reinterpret_cast<char *>(r), sizeof(r))) { v[0] ^= r[0]; v[1] ^= r[1]; } char t[33]; std::snprintf(t, sizeof(t), "%016llx%016llx", static_cast<unsigned long long>(v[0]), static_cast<unsigned long long>(v[1])); return t; }
std::string join(const std::vector<std::string> &parts) { std::string s; for (const std::string &p : parts) if (!p.empty()) s += (s.empty() ? "" : " · ") + p; return s; }

MediaItem jellyfinItem(const J &o) {
    MediaItem m; const std::string type = text(o, "Type"), year = text(o, "ProductionYear"); const J &user = at(o, "UserData");
    const bool video = type == "Movie" || type == "Episode" || type == "Video" || type == "MusicVideo";
    m.kind = video ? MediaItem::Video : MediaItem::Folder; m.key = text(o, "Id"); m.title = text(o, "Name"); m.overview = text(o, "Overview"); m.extra = text(o, "CollectionType");
    m.duration = number(o, "RunTimeTicks") / 1e7; m.resume = number(user, "PlaybackPositionTicks") / 1e7; m.played = truth(user, "Played"); m.episode = type == "Episode"; m.series = text(o, "SeriesId");
    const int s = int(number(o, "ParentIndexNumber", -1)), e = int(number(o, "IndexNumber", -1));
    if (m.episode) m.sub = join({ text(o, "SeriesName"), s >= 0 && e >= 0 ? "S" + std::to_string(s) + "E" + std::to_string(e) : "", m.duration > 0 ? minutes(m.duration) : "" });
    else m.sub = join({ year, video && m.duration > 0 ? minutes(m.duration) : "" });
    // a library of films or series opens on its categories: all, recently added, unwatched, genres
    m.level = type == "Series" ? "series" : m.extra == "movies" || m.extra == "tvshows" ? "library" : "items";
    m.wide = m.episode || type == "Video" || type == "CollectionFolder" || type == "UserView";
    if (const std::string tag = text(at(o, "ImageTags"), "Primary"); !tag.empty()) { m.picture = "/Items/" + m.key + "/Images/Primary?" + (m.wide ? "fillWidth=480" : "fillHeight=480") + "&quality=85&format=Jpg&tag=" + tag; m.pictureFile = m.key + "_" + tag; }
    if (const std::string tag = text(o, "SeriesPrimaryImageTag"); m.episode && !tag.empty() && !m.series.empty()) { m.cover = "/Items/" + m.series + "/Images/Primary?fillHeight=480&quality=85&format=Jpg&tag=" + tag; m.coverFile = m.series + "_" + tag; }
    return m;
}
MediaItem plexItem(const J &o) {
    MediaItem m; const std::string type = text(o, "type"), year = text(o, "year");
    const bool section = has(o, "agent") || (!has(o, "ratingKey") && has(o, "key")), video = !section && (type == "movie" || type == "episode" || type == "clip");
    m.kind = video ? MediaItem::Video : MediaItem::Folder; m.key = section ? "/library/sections/" + text(o, "key") : text(o, "key"); m.rating = text(o, "ratingKey"); m.title = text(o, "title"); m.overview = text(o, "summary");
    m.duration = number(o, "duration") / 1000; m.resume = number(o, "viewOffset") / 1000; m.played = number(o, "viewCount") > 0; m.episode = type == "episode"; m.season = text(o, "parentRatingKey"); m.level = section ? "section" : "plex";
    if (m.episode) m.sub = join({ text(o, "grandparentTitle"), has(o, "parentIndex") ? "S" + text(o, "parentIndex") + "E" + text(o, "index") : "", m.duration > 0 ? minutes(m.duration) : "" });
    else m.sub = join({ year, video && m.duration > 0 ? minutes(m.duration) : "" });
    m.part = text(first(at(first(at(o, "Media")), "Part")), "key"); m.wide = m.episode || type == "clip" || section;
    if (const std::string thumb = text(o, "thumb"); !thumb.empty()) { m.picture = std::string("/photo/:/transcode?width=") + (m.wide ? "480&height=270" : "320&height=480") + "&minSize=1&upscale=1&url=" + net::escape(thumb); m.pictureFile = hash(thumb); }
    if (m.episode) { m.series = text(o, "grandparentRatingKey"); std::string thumb = text(o, "grandparentThumb"); if (thumb.empty()) thumb = text(o, "parentThumb"); if (!thumb.empty()) { m.cover = "/photo/:/transcode?width=320&height=480&minSize=1&upscale=1&url=" + net::escape(thumb); m.coverFile = hash(thumb) + "_cover"; } }
    return m;
}
MediaItem folder(const Text *name, const std::string &level, const std::string &key, const std::string &extra = "") { MediaItem m; m.name = name; m.level = level; m.key = key; m.extra = extra; m.wide = true; return m; }
std::vector<MediaItem> categories(bool plex, const std::string &id, const std::string &extra) {
    if (plex) return { folder(&tr::mediaAll, "plex", id + "/all"), folder(&tr::mediaRecent, "plex", id + "/recentlyAdded"), folder(&tr::mediaUnwatched, "plex", id + "/unwatched"), folder(&tr::mediaGenres, "plex-genres", id + "/genre") };
    return { folder(&tr::mediaAll, "items", id, extra + ";all"), folder(&tr::mediaRecent, "items", id, extra + ";recent"), folder(&tr::mediaUnwatched, "items", id, extra + ";unwatched"), folder(&tr::mediaGenres, "genres", id, extra) };
}
const char *nameOf(MediaLibrary::Kind k) { return k == MediaLibrary::Kind::Plex ? "plex" : k == MediaLibrary::Kind::Files ? "files" : "jellyfin"; }
const Text *trouble(int status) { return status == 401 ? &tr::mediaAgain : &tr::mediaUnreachable; }
}  // namespace

// ---- threads

MediaLibrary::~MediaLibrary() { stop(); quit_ = true; { std::lock_guard l(m_); } cv_.notify_all(); for (std::thread &t : threads_) if (t.joinable()) t.join(); }
void MediaLibrary::push(int which, std::function<void()> job) {
    { std::lock_guard l(m_); jobs_[which].push_back(std::move(job)); if (!threads_[which].joinable()) threads_[which] = std::thread([this, which] { work(which); }); }
    cv_.notify_all();
}
void MediaLibrary::work(int which) {
    for (;;) {
        std::function<void()> job;
        { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || !jobs_[which].empty(); });
          if (jobs_[which].empty()) return;
          if (quit_ && which != 2) return;             // (where a film was left is still told)
          job = std::move(jobs_[which].front()); jobs_[which].pop_front(); }
        job();
    }
}

// ---- the servers

void MediaLibrary::load() {
    servers_.clear(); std::ifstream f(folder_ + "/servers.json"); const J j = J::parse(f, nullptr, false); device_ = text(j, "device");
    if (const J &list = at(j, "servers"); list.is_array()) for (const J &o : list) { Server s{ text(o, "id"), text(o, "kind"), text(o, "name"), text(o, "url"), text(o, "user"), text(o, "token"), {} }; if (const J &u = at(o, "uris"); u.is_array()) for (const J &x : u) if (x.is_string()) s.uris.push_back(x.get<std::string>()); if (!s.id.empty()) servers_.push_back(s); }
    if (device_.empty()) { device_ = randomId(); save(); }
}
void MediaLibrary::save() {
    J list = J::array(); for (const Server &s : servers_) if (s.kind != "files") list.push_back({ { "id", s.id }, { "kind", s.kind }, { "name", s.name }, { "url", s.url }, { "user", s.user }, { "token", s.token }, { "uris", s.uris } });
    const std::string file = folder_ + "/servers.json", part = file + ".new"; const std::string all = J{ { "device", device_ }, { "servers", list } }.dump(1, ' ', false, J::error_handler_t::replace);
    unlink(part.c_str()); bool ok = false;      // (made for VeyAmux only before anything is written to it)
    if (const int fd = ::open(part.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0600); fd >= 0) { ::close(fd); std::ofstream f(part); f << all; ok = bool(f.flush()); }
    if (!ok || std::rename(part.c_str(), file.c_str()) != 0) logLine("media: the servers could not be kept");
}
std::vector<std::string> MediaLibrary::headers(const Server &s) const {
    if (s.kind == "jellyfin") return { "Accept: application/json", "Authorization: MediaBrowser Client=\"VeyAmux\", Device=\"PS5\", DeviceId=\"" + device_ + "\", Version=\"" + kVersion + "\"" + (s.token.empty() ? "" : ", Token=\"" + s.token + "\"") };
    std::vector<std::string> h{ "Accept: application/json", "X-Plex-Product: VeyAmux", std::string("X-Plex-Version: ") + kVersion, "X-Plex-Client-Identifier: " + device_, "X-Plex-Platform: PlayStation 5", "X-Plex-Device-Name: PS5" };
    if (!s.token.empty()) h.push_back("X-Plex-Token: " + s.token);
    return h;
}
// the first of a Plex server's addresses that answers: the home network's before the internet's, the relay last
std::string MediaLibrary::base(const Server &s) {
    if (s.kind != "plex") return s.url;
    { std::lock_guard l(m_); if (const auto i = answering_.find(s.id); i != answering_.end()) return i->second; }
    for (const std::string &u : s.uris) {
        net::Request r; r.url = u + "/identity"; r.headers = headers(s); r.seconds = 4; r.stop = &quit_;
        if (net::fetch(r).ok()) { std::lock_guard l(m_); return answering_[s.id] = u; }
        if (quit_) break;
    }
    return {};
}
net::Reply MediaLibrary::get(const Server &s, const std::string &path, int seconds, bool always) {
    net::Request r; const std::string b = base(s); if (b.empty()) return {};
    r.url = b + path; r.headers = headers(s); r.seconds = seconds; r.stop = always ? nullptr : &quit_; const net::Reply a = net::fetch(r);
    if (a.status == 0 && s.kind == "plex") { std::lock_guard l(m_); answering_.erase(s.id); }                // (another address next time)
    return a;
}
net::Reply MediaLibrary::post(const Server &s, const std::string &path, const std::string &json) {
    net::Request r; r.url = base(s) + path; r.headers = headers(s); r.headers.push_back("Content-Type: application/json"); r.post = true; r.body = json; r.seconds = 10; return net::fetch(r);
}

// ---- where it is

void MediaLibrary::open(Kind kind, const std::string &folder) {
    const std::string name = nameOf(kind); ++number_; ++signNumber_;
    { std::lock_guard l(m_); kind_ = kind; if (folder_ != folder) { folder_ = folder; for (const std::string &d : { folder.substr(0, folder.rfind('/')), folder, folder + "/pictures" }) mkdir(d.c_str(), 0777); load(); }
      if (kind == Kind::Files) { const std::string home = folder.substr(0, folder.rfind('/')); mkdir((home + "/films").c_str(), 0777); chmod((home + "/films").c_str(), 0777); own_.open(folder + "/films.json", FilmFiles::usual(home)); if (std::none_of(servers_.begin(), servers_.end(), [](const Server &s) { return s.kind == "files"; })) servers_.push_back({ "files", "files", "", "", "", "", {} }); }
      current_ = -1; for (size_t i = 0; i < servers_.size() && current_ < 0; ++i) if (servers_[i].kind == name) current_ = int(i);
      view_ = {}; levels_ = { { current_ >= 0 ? servers_[size_t(current_)].name : "", "root", "", "" } }; }
    if (current_ < 0) askSignIn(); else list();
}
MediaLibrary::View MediaLibrary::view() {
    std::lock_guard l(m_); View v = view_; if (!v.signIn) for (const Level &x : levels_) v.path.push_back(x.title); return v;
}
void MediaLibrary::say(const Text *t) { std::lock_guard l(m_); view_.message = t; view_.busy = false; }
void MediaLibrary::done(std::vector<MediaItem> items, int number, const Text *message) {
    std::lock_guard l(m_); if (number != number_) return;
    view_.busy = false; view_.message = message; view_.items = std::move(items); ++view_.number; wanted_.clear();
    if (levels_.size() == 1 && kind_ != Kind::Files) {        // at the top: the way to more servers, and out
        std::vector<const Server *> same; for (const Server &s : servers_) if (s.kind == nameOf(kind_)) same.push_back(&s);
        for (const Server *s : same) if (s != &servers_[size_t(current_)]) { MediaItem m; m.title = s->name; m.level = "server"; m.key = s->id; m.wide = true; view_.items.push_back(m); }
        MediaItem add = folder(&tr::mediaAdd, "", ""), out = folder(&tr::mediaSignOut, "", ""); add.kind = MediaItem::AddServer; out.kind = MediaItem::SignOut; view_.items.push_back(add); view_.items.push_back(out);
    }
}
void MediaLibrary::list() {
    Server s; Level l; const int number = ++number_;
    { std::lock_guard g(m_); if (current_ < 0) return; s = servers_[size_t(current_)]; l = levels_.back(); view_.items.clear(); view_.message = nullptr; view_.busy = true; view_.signIn = false; ++view_.number; }
    push(0, [this, s, l, number] { if (number == number_) listing(s, l, number); });
}
void MediaLibrary::again() { bool sign; { std::lock_guard l(m_); sign = view_.signIn; } if (sign) { if (kind_ == Kind::Jellyfin) search(); else signIn(""); } else list(); }
void MediaLibrary::enter(int item) {
    MediaItem m; { std::lock_guard l(m_); if (item < 0 || item >= int(view_.items.size())) return; m = view_.items[size_t(item)]; }
    if (m.kind == MediaItem::AddServer) { askSignIn(); return; }
    if (m.kind == MediaItem::SignOut) {
        { std::lock_guard l(m_); if (current_ < 0) return; const std::string id = servers_[size_t(current_)].id; servers_.erase(servers_.begin() + current_); answering_.erase(id); save(); }
        open(kind_, folder_); return;
    }
    if (m.kind != MediaItem::Folder) return;
    { std::lock_guard l(m_);
      if (m.level == "server") { for (size_t i = 0; i < servers_.size(); ++i) if (servers_[i].id == m.key) current_ = int(i); levels_ = { { m.title, "root", "", "" } }; }
      else levels_.push_back({ m.title, m.level, m.key, m.extra, m.name }); }
    list();
}
bool MediaLibrary::back() {
    { std::lock_guard l(m_);
      if (view_.signIn) { ++signNumber_; if (current_ < 0) return false; view_.signIn = false; view_.code.clear(); }      // (adding another one was given up)
      else { if (levels_.size() <= 1) return false; levels_.pop_back(); } }
    list(); return true;
}

void MediaLibrary::find(const std::string &text) {
    { std::lock_guard l(m_); if (text.empty() || view_.signIn || current_ < 0 || kind_ == Kind::Files) return; if (levels_.back().kind == "search") levels_.pop_back(); levels_.push_back({ "“" + text + "”", "search", text, "" }); }
    list();
}

// ---- what a place holds

void MediaLibrary::files(const Level &l, int number) {
    std::vector<FilmFiles::Item> all; { std::lock_guard g(m_); all = l.kind == "root" ? own_.places() : l.kind == "resume" ? own_.begun() : own_.list(l.id); } std::vector<MediaItem> out;
    if (l.kind == "root") { bool begun; { std::lock_guard g(m_); begun = !own_.begun().empty(); } if (begun) out.push_back(folder(&tr::mediaResume, "resume", "")); }
    for (const FilmFiles::Item &i : all) {
        MediaItem m; m.kind = i.folder ? MediaItem::Folder : MediaItem::Video; m.key = i.path; m.level = "folder"; m.title = i.title; m.sub = i.sub; m.pictureFile = i.picture; m.wide = i.picture.empty(); m.episode = i.episode; m.played = i.played; m.resume = i.at; m.duration = i.duration;
        if (m.duration > 0) m.sub += " · " + minutes(m.duration);
        out.push_back(m);
    }
    done(std::move(out), number);
}

void MediaLibrary::listing(Server s, Level l, int number) {
    if (s.kind == "files") { files(l, number); return; }
    std::vector<MediaItem> out; int status = 0; const std::string user = "userId=" + s.user, fields = "&Fields=Overview&EnableImageTypes=Primary&ImageTypeLimit=1";
    const auto ask = [&](const std::string &path, const std::string &older = "") { net::Reply r = get(s, path); if (r.status == 404 && !older.empty()) r = get(s, older); status = r.status; return r.ok() ? parse(r.body) : J(); };       // (older: before Jellyfin 10.9)
    if (s.kind == "jellyfin") {
        const auto fill = [&](const J &j) { const J &a = j.is_array() ? j : at(j, "Items"); if (a.is_array()) for (const J &o : a) { const std::string c = text(o, "CollectionType"); if (c != "music" && c != "books" && c != "photos" && c != "livetv") out.push_back(jellyfinItem(o)); } };
        if (l.kind == "root") {
            fill(ask("/UserViews?" + user, "/Users/" + s.user + "/Views")); if (status == 200) out.insert(out.begin(), folder(&tr::mediaResume, "resume", ""));
        } else if (l.kind == "resume") fill(ask("/UserItems/Resume?" + user + "&Limit=40&MediaTypes=Video" + fields, "/Users/" + s.user + "/Items/Resume?Limit=40&MediaTypes=Video" + fields));
        else if (l.kind == "search") fill(ask("/Items?" + user + "&searchTerm=" + net::escape(l.id) + "&Recursive=true&IncludeItemTypes=Movie,Series,Episode&Limit=60" + fields));
        else if (l.kind == "series") fill(ask("/Shows/" + l.id + "/Seasons?" + user + fields));
        else if (l.kind == "library") { out = categories(false, l.id, l.extra); status = 200; }
        else if (l.kind == "genres") {
            const J j = ask("/Genres?" + user + "&ParentId=" + l.id + "&IncludeItemTypes=" + (l.extra == "tvshows" ? "Series" : "Movie") + "&SortBy=SortName");
            if (const J &a = at(j, "Items"); a.is_array()) for (const J &o : a) { MediaItem m = folder(nullptr, "items", l.id, l.extra + ";genre:" + text(o, "Id")); m.title = text(o, "Name"); out.push_back(m); }
        } else {
            const std::string collection = l.extra.substr(0, l.extra.find(';')), view = l.extra.find(';') == std::string::npos ? "" : l.extra.substr(l.extra.find(';') + 1);
            std::string q = "/Items?" + user + "&ParentId=" + l.id + fields;
            if (collection == "movies") q += "&Recursive=true&IncludeItemTypes=Movie"; else if (collection == "tvshows") q += "&Recursive=true&IncludeItemTypes=Series";
            q += view == "recent" ? "&SortBy=DateCreated&SortOrder=Descending&Limit=60" : collection.empty() ? "&SortBy=ParentIndexNumber,IndexNumber,SortName" : "&SortBy=SortName&SortOrder=Ascending";
            if (view == "unwatched") q += "&Filters=IsUnplayed";
            if (view.compare(0, 6, "genre:") == 0) q += "&GenreIds=" + view.substr(6);
            fill(ask(q));
        }
    } else {
        const auto fill = [&](const J &j) { const J &c = at(j, "MediaContainer"); for (const char *k : { "Directory", "Metadata" }) if (const J &a = at(c, k); a.is_array()) for (const J &o : a) { const std::string t = text(o, "type"); if (l.kind == "root" ? t == "movie" || t == "show" : t != "artist" && t != "album" && t != "track" && t != "photo") out.push_back(plexItem(o)); } };
        if (l.kind == "root") { fill(ask("/library/sections")); if (status == 200) out.insert(out.begin(), folder(&tr::mediaResume, "plex", "/library/onDeck")); }
        else if (l.kind == "search") {
            const J j = ask("/hubs/search?limit=40&query=" + net::escape(l.id));
            if (const J &hubs = at(at(j, "MediaContainer"), "Hub"); hubs.is_array()) for (const J &h : hubs) if (const std::string t = text(h, "type"); t == "movie" || t == "show" || t == "episode") if (const J &a = at(h, "Metadata"); a.is_array()) for (const J &o : a) out.push_back(plexItem(o));
        } else if (l.kind == "section") { out = categories(true, l.id, ""); status = 200; }
        else if (l.kind == "plex-genres") {
            const J j = ask(l.id); const std::string section = l.id.substr(0, l.id.rfind('/'));
            if (const J &a = at(at(j, "MediaContainer"), "Directory"); a.is_array()) for (const J &o : a) { MediaItem m = folder(nullptr, "plex", section + "/all?genre=" + text(o, "key")); m.title = text(o, "title"); out.push_back(m); }
        } else fill(ask(l.id));
    }
    // Inside a season each episode has its own picture. Anywhere else (what one is in the middle of, what is new) it stands among films and other series, and shows its series' poster
    const bool season = l.kind != "resume" && l.kind != "search" && l.id != "/library/onDeck" && !out.empty() && std::all_of(out.begin(), out.end(), [&](const MediaItem &m) { return m.episode && m.series == out[0].series; });
    if (!season) for (MediaItem &m : out) if (m.episode && !m.cover.empty()) { m.picture = m.cover; m.pictureFile = m.coverFile; m.wide = false; }
    done(std::move(out), number, status == 200 ? nullptr : trouble(status));
}

// pictures: fetched when they are on the screen, the last wanted first, and kept
void MediaLibrary::want(int item) {
    { std::lock_guard l(m_); if (item < 0 || item >= int(view_.items.size())) return; const MediaItem &m = view_.items[size_t(item)];
      if (m.pictureFile.empty() || m.pictureFile[0] == '/' || std::find(wanted_.begin(), wanted_.end(), item) != wanted_.end()) return;
      wanted_.push_front(item); if (wanted_.size() > 1) return; }
    push(1, [this] { pictures(); });
}
void MediaLibrary::pictures() {
    while (!quit_) {
        Server s; MediaItem m; int item, number;
        { std::lock_guard l(m_); if (wanted_.empty() || current_ < 0) return; item = wanted_.front(); number = view_.number; m = view_.items[size_t(item)]; s = servers_[size_t(current_)]; }
        const std::string dir = folder_ + "/pictures/", file = dir + hash(s.id + m.pictureFile) + ".jpg"; struct stat st{}; bool there = stat(file.c_str(), &st) == 0 && st.st_size > 0;
        if (!there && !fetched_.count(file)) {
            fetched_.insert(file); const net::Reply r = get(s, m.picture, 30);
            if (r.status == 200 && !r.body.empty()) { const std::string part = file + ".new"; { std::ofstream f(part, std::ios::binary); f << r.body; there = bool(f.flush()); } there = there && std::rename(part.c_str(), file.c_str()) == 0; }
        }
        std::lock_guard l(m_); if (number != view_.number) continue;
        wanted_.erase(std::remove(wanted_.begin(), wanted_.end(), item), wanted_.end()); MediaItem &to = view_.items[size_t(item)]; to.pictureFile = there ? file : "";
    }
}

// ---- signing in

std::string MediaLibrary::address(std::string u) {
    u.erase(0, u.find_first_not_of(" "));
    while (!u.empty() && (u.back() == ' ' || u.back() == '/')) u.pop_back();
    if (u.empty()) return u;
    const bool own = u.compare(0, 7, "http://") == 0 || u.compare(0, 8, "https://") == 0; if (!own) u = "http://" + u;
    if (u.size() > 4 && u.compare(u.size() - 4, 4, "/web") == 0) u.resize(u.size() - 4);
    const size_t from = u.find("://") + 3; if (!own && u.find_first_of(":/", from) == std::string::npos) u += ":8096";     // Jellyfin's own port
    return u;
}
void MediaLibrary::askSignIn() {
    { std::lock_guard l(m_); view_ = {}; view_.signIn = true; ++number_; }
    if (kind_ == Kind::Jellyfin) search(); else signIn("");
}
void MediaLibrary::search() {
    const int number = ++signNumber_; { std::lock_guard l(m_); if (view_.searching) return; view_.searching = true; view_.message = nullptr; view_.code.clear(); }
    push(1, [this, number] { const std::vector<net::Found> f = net::findJellyfin(2.5); std::lock_guard l(m_); view_.searching = false; if (number == signNumber_) view_.found = f; });
}
void MediaLibrary::signIn(const std::string &typed) {
    const int number = ++signNumber_; { std::lock_guard l(m_); view_.busy = true; view_.message = nullptr; view_.code.clear(); }
    if (kind_ == Kind::Plex) push(0, [this, number] { plexCode(number); }); else push(0, [this, number, u = address(typed)] { quickConnect(u, number); });
}
void MediaLibrary::signedIn(const std::string &url, const std::string &name, const std::string &answer) {
    const J j = parse(answer); Server s; s.kind = "jellyfin"; s.url = url; s.name = name.empty() ? net::hostOf(url) : name; s.user = text(at(j, "User"), "Id"); s.token = text(j, "AccessToken"); s.id = "jf-" + hash(url + s.user);
    if (s.token.empty() || s.user.empty()) { say(&tr::mediaFailed); return; }
    { std::lock_guard l(m_); servers_.erase(std::remove_if(servers_.begin(), servers_.end(), [&](const Server &o) { return o.id == s.id; }), servers_.end()); servers_.push_back(s); save(); current_ = int(servers_.size()) - 1; levels_ = { { s.name, "root", "", "" } }; view_ = {}; }
    logLine("media: signed in to a Jellyfin server"); list();
}
void MediaLibrary::quickConnect(std::string url, int number) {
    Server s; s.kind = "jellyfin"; s.url = url; const net::Reply info = get(s, "/System/Info/Public", 8); if (number != signNumber_) return;
    if (!info.ok()) { say(&tr::mediaUnreachable); return; }
    const std::string name = text(parse(info.body), "ServerName"); net::Reply r = post(s, "/QuickConnect/Initiate", ""); if (r.status == 404 || r.status == 405) r = get(s, "/QuickConnect/Initiate");
    if (r.status == 401 || r.status == 403) { say(&tr::mediaQuickOff); return; }
    const J j = parse(r.body); const std::string secret = text(j, "Secret"), code = text(j, "Code"); if (!r.ok() || secret.empty()) { say(&tr::mediaFailed); return; }
    { std::lock_guard l(m_); if (number != signNumber_) return; view_.busy = false; view_.code = code; view_.address = name.empty() ? net::hostOf(url) : name; }
    for (int i = 0; i < 300 && number == signNumber_ && !quit_; ++i) {      // ten minutes
        for (int k = 0; k < 20 && number == signNumber_ && !quit_; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (number != signNumber_ || quit_) return;
        const net::Reply c = get(s, "/QuickConnect/Connect?Secret=" + net::escape(secret)); if (c.status == 0) continue;
        if (!c.ok()) break;
        if (!truth(parse(c.body), "Authenticated")) continue;
        const net::Reply in = post(s, "/Users/AuthenticateWithQuickConnect", J{ { "Secret", secret } }.dump()); if (number != signNumber_) return;
        if (in.ok()) signedIn(url, name, in.body); else break;
        return;
    }
    if (number == signNumber_ && !quit_) { { std::lock_guard l(m_); view_.code.clear(); } say(&tr::mediaFailed); }
}
void MediaLibrary::plexCode(int number) {
    Server plex; plex.kind = "plex"; std::string root = "https://plex.tv";
#if defined(PS5_HOST_REFERENCE)
    if (const char *t = std::getenv("VEYAMUX_PLEX")) root = t;
#endif
    const auto ask = [&](const std::string &path, bool post) { net::Request r; r.url = root + path; r.headers = headers(plex); r.post = post; r.stop = &quit_; return net::fetch(r); };
    const net::Reply r = ask("/api/v2/pins", true); const J j = parse(r.body); const std::string id = text(j, "id"), code = text(j, "code"); if (number != signNumber_) return;
    if (!r.ok() || id.empty() || code.empty()) { say(&tr::mediaPlexAway); return; }
    { std::lock_guard l(m_); view_.busy = false; view_.code = code; view_.address = "plex.tv/link"; }
    for (int i = 0; i < 300 && number == signNumber_ && !quit_; ++i) {
        for (int k = 0; k < 20 && number == signNumber_ && !quit_; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (number != signNumber_ || quit_) return;
        plex.token = text(parse(ask("/api/v2/pins/" + id, false).body), "authToken"); if (plex.token.empty()) continue;
        // every server of the account, with its own key and its addresses
        const net::Reply list = ask("/api/v2/resources?includeHttps=1&includeRelay=1", false); const J all = parse(list.body); std::vector<Server> found;
        if (all.is_array()) for (const J &o : all) {
            if (("," + text(o, "provides") + ",").find(",server,") == std::string::npos) continue;
            Server s; s.kind = "plex"; s.id = "plex-" + hash(text(o, "clientIdentifier")); s.name = text(o, "name"); s.token = text(o, "accessToken"); std::vector<std::string> near, far, relay;
            if (const J &c = at(o, "connections"); c.is_array()) for (const J &x : c) (truth(x, "relay") ? relay : truth(x, "local") ? near : far).push_back(text(x, "uri"));
            s.uris = near; s.uris.insert(s.uris.end(), far.begin(), far.end()); s.uris.insert(s.uris.end(), relay.begin(), relay.end()); if (!s.uris.empty() && !s.token.empty()) found.push_back(s);
        }
        if (number != signNumber_) return;
        if (found.empty()) { { std::lock_guard l(m_); view_.code.clear(); } say(list.ok() ? &tr::mediaNoServers : &tr::mediaPlexAway); return; }
        { std::lock_guard l(m_);
          for (const Server &s : found) { servers_.erase(std::remove_if(servers_.begin(), servers_.end(), [&](const Server &o) { return o.id == s.id; }), servers_.end()); }
          current_ = int(servers_.size()); servers_.insert(servers_.end(), found.begin(), found.end()); answering_.clear(); save(); levels_ = { { found[0].name, "root", "", "" } }; view_ = {}; }
        logLine("media: signed in to Plex, %zu servers", found.size()); this->list(); return;
    }
    if (number == signNumber_ && !quit_) { { std::lock_guard l(m_); view_.code.clear(); } say(&tr::mediaFailed); }
}

// ---- playing

bool MediaLibrary::play(const MediaItem &it, bool fromStart, MediaSource &out) {
    stop(); Server s; int film;
    { std::lock_guard l(m_); if (current_ < 0) return false; s = servers_[size_t(current_)]; if (s.kind == "plex" && it.part.empty()) { view_.message = &tr::mediaCannot; return false; }
      from_ = s; now_ = it; film = ++film_; playing_ = true; parts_.clear(); subtitles_.clear(); hasNext_ = false; at_ = fromStart ? 0 : it.resume; length_ = it.duration; told_ = 0; paused_ = false;
      for (size_t i = 0; it.episode && i + 1 < view_.items.size(); ++i) if (view_.items[i].key == it.key && view_.items[i + 1].episode && view_.items[i + 1].kind == MediaItem::Video) { next_ = view_.items[i + 1]; hasNext_ = true; } }
    std::string b; { std::lock_guard l(m_); const auto i = answering_.find(s.id); b = s.kind == "plex" ? (i == answering_.end() ? s.uris[0] : i->second) : s.url; }
    out.url = s.kind == "files" ? it.key : s.kind == "plex" ? b + it.part : b + "/Videos/" + it.key + "/stream?static=true"; out.headers = s.kind == "files" ? std::vector<std::string>{} : headers(s); out.title = it.title; out.start = fromStart || it.resume < 5 ? 0 : it.resume;
    push(2, [this, s, it, a = at_] { report(s, it, a, it.duration, false, 0); }); push(1, [this, s, it, film] { extras(s, it, film); }); return true;
}
void MediaLibrary::progress(double where, double duration, bool paused, bool ended) {
    std::lock_guard l(m_); if (!playing_) return;
    if (duration > 0) length_ = duration;
    at_ = ended ? length_ : where; const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!told_) told_ = now;
    if (now - told_ < 10 && paused == paused_) return;
    told_ = now; paused_ = paused; jobs_[2].push_back([this, s = from_, it = now_, a = at_, d = length_, paused] { report(s, it, a, d, paused, 1); }); cv_.notify_all();
}
void MediaLibrary::stop() {
    { std::lock_guard l(m_); if (!playing_) return; playing_ = false; ++film_; const bool seen = length_ > 0 && at_ > length_ * .92;
      jobs_[2].push_back([this, s = from_, it = now_, a = at_, d = length_, seen] { report(s, it, a, d, true, seen ? 3 : 2); }); }
    cv_.notify_all();
}
void MediaLibrary::report(Server s, MediaItem it, double where, double duration, bool paused, int state) {
    const bool end = state >= 2; if (state == 3) where = duration;
    if (s.kind == "files") { if (state) { std::lock_guard l(m_); own_.seen(it.key, where, duration, end); } return; }
    if (s.kind == "jellyfin") {
        post(s, state == 0 ? "/Sessions/Playing" : end ? "/Sessions/Playing/Stopped" : "/Sessions/Playing/Progress", J{ { "ItemId", it.key }, { "PositionTicks", int64_t(where * 1e7) }, { "CanSeek", true }, { "PlayMethod", "DirectStream" }, { "IsPaused", paused } }.dump());
        if (state == 3) post(s, "/UserPlayedItems/" + it.key + "?userId=" + s.user, "");
    } else {
        get(s, "/:/timeline?ratingKey=" + it.rating + "&key=" + net::escape("/library/metadata/" + it.rating) + "&state=" + (end ? "stopped" : paused ? "paused" : "playing") + "&time=" + std::to_string(int64_t(where * 1000)) + "&duration=" + std::to_string(int64_t(duration * 1000)), 10, true);
        if (state == 3) get(s, "/:/scrobble?identifier=com.plexapp.plugins.library&key=" + it.rating, 10, true);
    }
}
std::vector<MediaPart> MediaLibrary::parts() { std::lock_guard l(m_); return parts_; }
bool MediaLibrary::next(MediaItem &out) { std::lock_guard l(m_); if (!hasNext_) return false; out = next_; return true; }
std::vector<std::pair<std::string, std::string>> MediaLibrary::takeSubtitles() { std::lock_guard l(m_); return std::exchange(subtitles_, {}); }

// the intro and the credits, the episode after it, and subtitles that lie beside the film
void MediaLibrary::extras(Server s, MediaItem it, int film) {
    const auto still = [&] { std::lock_guard l(m_); return film == film_; };
    const auto part = [&](bool intro, double a, double b) { std::lock_guard l(m_); if (b > a && film == film_) parts_.push_back({ intro, a, b }); };
    const auto after = [&](const MediaItem &n) { std::lock_guard l(m_); if (film == film_ && !hasNext_) { next_ = n; hasNext_ = true; } };
    const auto subtitle = [&](const std::string &path, const std::string &name) { const net::Reply r = get(s, path); std::lock_guard l(m_); if (r.status == 200 && !r.body.empty() && film == film_) subtitles_.push_back({ name, r.body }); };
    if (s.kind == "files") { auto beside = FilmFiles::subtitles(it.key); std::lock_guard l(m_); if (film == film_) subtitles_ = std::move(beside); return; }
    bool known; { std::lock_guard l(m_); known = hasNext_; }
    if (s.kind == "jellyfin") {
        const J j = parse(get(s, "/MediaSegments/" + it.key + "?includeSegmentTypes=Intro&includeSegmentTypes=Outro").body);
        if (const J &a = at(j, "Items"); a.is_array()) for (const J &o : a) part(text(o, "Type") == "Intro", number(o, "StartTicks") / 1e7, number(o, "EndTicks") / 1e7);
        const J source = first(at(parse(get(s, "/Items/" + it.key + "?userId=" + s.user).body), "MediaSources"));
        if (const J &a = at(source, "MediaStreams"); a.is_array()) for (const J &o : a) if (still() && text(o, "Type") == "Subtitle" && truth(o, "IsExternal") && truth(o, "IsTextSubtitleStream", true))
            subtitle("/Videos/" + it.key + "/" + text(source, "Id") + "/Subtitles/" + text(o, "Index") + "/0/Stream.srt", join({ text(o, "Language"), text(o, "Title") }));
        if (!known && it.episode && !it.series.empty()) { const J e = parse(get(s, "/Shows/" + it.series + "/Episodes?userId=" + s.user + "&StartItemId=" + it.key + "&Limit=2&Fields=Overview").body); if (const J &a = at(e, "Items"); a.is_array() && a.size() >= 2) after(jellyfinItem(a[1])); }
    } else {
        const J m = first(at(at(parse(get(s, "/library/metadata/" + it.rating + "?includeMarkers=1").body), "MediaContainer"), "Metadata"));
        if (const J &a = at(m, "Marker"); a.is_array()) for (const J &o : a) if (const std::string t = text(o, "type"); t == "intro" || t == "credits") part(t == "intro", number(o, "startTimeOffset") / 1000, number(o, "endTimeOffset") / 1000);
        if (const J &a = at(first(at(first(at(m, "Media")), "Part")), "Stream"); a.is_array()) for (const J &o : a) { const std::string c = text(o, "codec"); if (still() && number(o, "streamType") == 3 && has(o, "key") && (c == "srt" || c == "ass" || c == "ssa" || c == "vtt" || c == "webvtt")) subtitle(text(o, "key"), join({ text(o, "languageCode"), text(o, "title") })); }
        if (!known && it.episode && !it.season.empty()) { const J e = parse(get(s, "/library/metadata/" + it.season + "/children").body); if (const J &a = at(at(e, "MediaContainer"), "Metadata"); a.is_array()) for (size_t i = 0; i + 1 < a.size(); ++i) if (text(a[i], "ratingKey") == it.rating) after(plexItem(a[i + 1])); }
    }
}

}  // namespace vey
