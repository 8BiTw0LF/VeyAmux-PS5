// What YouTube's answers say. The places things lie at are those SmartTube's MediaServiceCore (MIT) and PStube (GPL-3.0-or-later) look in; what is left
// out as an advertisement is what TizenTube (GPL-3.0) leaves out.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>

#include "../../external/tinygltf/json.hpp"
#include "tube.h"

namespace vey::tube {

namespace {
using J = nlohmann::json;
const J &none() { static const J j; return j; }
const J &at(const J &j, const char *key) { if (!j.is_object()) return none(); const auto i = j.find(key); return i == j.end() ? none() : *i; }
const J &at(const J &j, std::initializer_list<const char *> way) { const J *p = &j; for (const char *k : way) p = &at(*p, k); return *p; }
std::string str(const J &j, const char *key) { const J &v = at(j, key); return v.is_string() ? v.get<std::string>() : v.is_number_integer() ? std::to_string(v.get<long long>()) : ""; }
int num(const J &j, const char *key, int other = 0) { const J &v = at(j, key); return v.is_number() ? int(v.get<double>()) : v.is_string() ? std::atoi(v.get<std::string>().c_str()) : other; }
bool yes(const J &j, const char *key) { const J &v = at(j, key); return v.is_boolean() && v.get<bool>(); }
std::string words(const J &j) {                        // every way YouTube writes a text
    if (j.is_string()) return j.get<std::string>();
    std::string s = str(j, "simpleText"); if (s.empty()) s = str(j, "content"); if (!s.empty()) return s;
    if (const J &r = at(j, "runs"); r.is_array()) for (const J &x : r) s += str(x, "text");
    return s;
}
bool starts(const std::string &s, const char *with) { return s.compare(0, std::strlen(with), with) == 0; }
bool isVideo(const std::string &id) { return id.size() == 11 && id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos; }
const J *deep(const J &j, const std::function<bool(const J &)> &fits, int depth = 0) { if (depth > 24) return nullptr; if (j.is_object() && fits(j)) return &j; if (j.is_structured()) for (const J &x : j) if (const J *f = deep(x, fits, depth + 1)) return f; return nullptr; }
std::string channelIn(const J &j) { const J *b = deep(j, [](const J &x) { return starts(str(x, "browseId"), "UC"); }); return b ? str(*b, "browseId") : ""; }

std::string pictureOf(const J &j) {                    // the smallest that is wide enough
    const J *list = &at(j, "thumbnails"); if (!list->is_array()) list = &at(j, "sources"); if (!list->is_array()) list = &at(j, { "image", "sources" }); std::string best; int wide = 0;
    if (list->is_array()) for (const J &t : *list) { std::string u = str(t, "url"); const int w = num(t, "width"); if (starts(u, "//")) u = "https:" + u; if (!starts(u, "https://") || w > 1300) continue; if (best.empty() || (w >= 480 && (wide < 480 || w < wide)) || (wide < 480 && w > wide)) { best = u; wide = w; } }
    return best;
}
void overlays(const J &list, TubeItem &v, const J **title, const J **meta) {
    if (list.is_array()) for (const J &o : list) {
        if (const J &t = at(o, "thumbnailOverlayTimeStatusRenderer"); t.is_object()) { const std::string s = str(t, "style"); if (s == "LIVE") v.live = true; else if (s == "UPCOMING") v.soon = true; else if (s == "SHORTS") v.tall = true; if (s == "DEFAULT" || s.empty()) v.badge = words(at(t, "text")); }
        if (const J &r = at(o, "thumbnailOverlayResumePlaybackRenderer"); r.is_object()) v.seen = std::clamp(num(r, "percentDurationWatched"), 0, 100);
        if (const J &m = at(o, "tileMetadataRenderer"); m.is_object()) { if (title && !(*title)->is_structured()) *title = &at(m, "title"); if (meta && !(*meta)->is_object()) *meta = &m; }
        for (const char *k : { "thumbnailOverlayBadgeViewModel", "thumbnailBottomOverlayViewModel" }) {
            const J &b = at(o, k); const J &all = at(b, "thumbnailBadges").is_array() ? at(b, "thumbnailBadges") : at(b, "badges");
            if (all.is_array()) for (const J &x : all) { const J &m = at(x, "thumbnailBadgeViewModel"); const std::string s = str(m, "badgeStyle"), w = words(at(m, "text")); if (s.find("LIVE") != std::string::npos) v.live = true; else if (!w.empty() && w.size() < 12) v.badge = w; }
            if (const J &p = at(b, { "progressBar", "thumbnailOverlayProgressBarViewModel" }); p.is_object()) v.seen = std::clamp(num(p, "startPercent"), 0, 100);
        }
    }
}
bool whither(const J &command, TubeItem &v) {          // what choosing it does
    if (const J &w = at(command, "watchEndpoint"); w.is_object() && isVideo(str(w, "videoId"))) { v.kind = TubeItem::Video; v.id = str(w, "videoId"); v.list = str(w, "playlistId"); return true; }
    if (const J &r = at(command, "reelWatchEndpoint"); r.is_object() && isVideo(str(r, "videoId"))) { if (at(command, { "reelWatchEndpoint", "adClientParams", "isAd" }).is_boolean()) return false; v.kind = TubeItem::Video; v.id = str(r, "videoId"); v.tall = true; return true; }
    if (const J &p = at(command, "watchPlaylistEndpoint"); p.is_object() && !str(p, "playlistId").empty()) { v.kind = TubeItem::List; v.id = "VL" + str(p, "playlistId"); return true; }
    if (const J &b = at(command, "browseEndpoint"); b.is_object()) { const std::string id = str(b, "browseId"); v.kind = starts(id, "UC") ? TubeItem::Channel : TubeItem::List; v.id = id; v.params = str(b, "params"); return starts(id, "UC") || starts(id, "VL"); }
    return false;
}
bool tile(const J &t, TubeItem &v) {                   // a card of the TV app
    const J &head = at(t, { "header", "tileHeaderRenderer" }); const J *title = &at(t, { "metadata", "tileMetadataRenderer", "title" }), *meta = &at(t, { "metadata", "tileMetadataRenderer" });
    if (!whither(at(t, "onSelectCommand"), v)) return false;
    if (str(t, "contentType") == "TILE_CONTENT_TYPE_PLAYLIST" && v.kind == TubeItem::Video && !v.list.empty()) { v.kind = TubeItem::List; v.id = "VL" + v.list; }
    if (str(t, "style") == "TILE_STYLE_YTLR_SHORTS") v.tall = true;
    overlays(at(head, "thumbnailOverlays"), v, &title, &meta); if (!title->is_structured()) title = &at(head, "title"); v.title = words(*title); v.picture = pictureOf(at(head, "thumbnail")); v.channelId = v.kind == TubeItem::Channel ? v.id : channelIn(t);
    if (const J &lines = at(*meta, "lines"); lines.is_array()) for (size_t i = 0; i < lines.size(); ++i) {
        std::string s; if (const J &items = at(lines[i], { "lineRenderer", "items" }); items.is_array()) for (const J &x : items) { const J &l = at(x, "lineItemRenderer"); const std::string w = words(at(l, "text")); if (w.empty() || w == "•" || w == "·") continue; const std::string b = str(at(l, { "badge", "metadataBadgeRenderer" }), "style"); if (b.find("LIVE") != std::string::npos) v.live = true; s += (s.empty() ? "" : " · ") + w; }
        if (s.empty()) continue;
        if (v.channel.empty() && v.kind == TubeItem::Video && i == 0 && lines.size() > 1) v.channel = s; else v.detail += (v.detail.empty() ? "" : " · ") + s;
    }
    return true;
}
bool lockup(const J &l, TubeItem &v) {
    if (!whither(at(l, { "rendererContext", "commandContext", "onTap", "innertubeCommand" }), v)) return false;
    const std::string kind = str(l, "contentType"); if (kind == "LOCKUP_CONTENT_TYPE_PLAYLIST" && v.kind == TubeItem::Video) { v.kind = TubeItem::List; v.id = "VL" + (v.list.empty() ? str(l, "contentId") : v.list); } if (kind == "LOCKUP_CONTENT_TYPE_SHORT") v.tall = true;
    const J &meta = at(l, { "metadata", "lockupMetadataViewModel" }), &pic = at(l, { "contentImage", "thumbnailViewModel" }).is_object() ? at(l, { "contentImage", "thumbnailViewModel" }) : at(l, { "contentImage", "collectionThumbnailViewModel", "primaryThumbnail", "thumbnailViewModel" });
    v.title = words(at(meta, "title")); v.picture = pictureOf(at(pic, "image")); overlays(at(pic, "overlays"), v, nullptr, nullptr); v.channelId = channelIn(l);
    if (const J &rows = at(meta, { "metadata", "contentMetadataViewModel", "metadataRows" }); rows.is_array()) for (size_t i = 0; i < rows.size(); ++i) { std::string s; if (const J &parts = at(rows[i], "metadataParts"); parts.is_array()) for (const J &p : parts) if (const std::string w = words(at(p, "text")); !w.empty()) s += (s.empty() ? "" : " · ") + w; if (s.empty()) continue; if (v.channel.empty() && i == 0 && rows.size() > 1) v.channel = s; else v.detail += (v.detail.empty() ? "" : " · ") + s; }
    return true;
}
bool plain(const J &r, TubeItem &v) {                  // the web's own
    const std::string id = str(r, "videoId"); if (!isVideo(id)) return false;
    v.id = id; v.title = words(at(r, "title")); if (v.title.empty()) v.title = words(at(r, "headline")); v.channel = words(at(r, "longBylineText")); if (v.channel.empty()) v.channel = words(at(r, "shortBylineText")); v.detail = words(at(r, "shortViewCountText")); if (v.detail.empty()) v.detail = words(at(r, "viewCountText"));
    if (const std::string when = words(at(r, "publishedTimeText")); !when.empty()) v.detail += (v.detail.empty() ? "" : " · ") + when;
    v.badge = words(at(r, "lengthText")); v.picture = pictureOf(at(r, "thumbnail")); v.channelId = channelIn(r); overlays(at(r, "thumbnailOverlays"), v, nullptr, nullptr); return true;
}

void gather(const J &j, std::vector<TubeItem> &out, int depth = 0) {
    if (depth > 60 || out.size() >= 600 || !j.is_structured()) return;
    if (j.is_array()) { for (const J &x : j) gather(x, out, depth + 1); return; }
    for (auto i = j.begin(); i != j.end(); ++i) {
        const std::string &k = i.key(); TubeItem v; bool known = true, ok = false;
        if (k == "adSlotRenderer" || k == "promotedVideoRenderer" || k == "searchPyvRenderer" || k == "promotedSparklesWebRenderer" || k == "feedNudgeRenderer" || k == "menu" || k == "onLongPressCommand") continue;
        if (k == "tileRenderer") ok = tile(*i, v); else if (k == "lockupViewModel") ok = lockup(*i, v);
        else if (k == "videoRenderer" || k == "gridVideoRenderer" || k == "compactVideoRenderer" || k == "playlistVideoRenderer" || k == "reelItemRenderer") ok = plain(*i, v); else known = false;
        if (!known) { gather(*i, out, depth + 1); continue; }
        if (ok && !v.title.empty() && std::none_of(out.begin(), out.end(), [&](const TubeItem &o) { return o.id == v.id && o.params == v.params; })) out.push_back(std::move(v));
    }
}
bool shelf(const std::string &k) { return k == "shelfRenderer" || k == "richShelfRenderer" || k == "reelShelfRenderer"; }
std::string goesOn(const J &j, bool inside, int depth = 0) {        // the way to more; not into a row, unless it is that row's that is asked for
    if (depth > 60 || !j.is_structured()) return {};
    if (j.is_object()) {
        for (const char *k : { "nextContinuationData", "reloadContinuationData" }) if (const std::string t = str(at(j, k), "continuation"); !t.empty()) return t;
        if (const std::string t = str(at(j, "continuationCommand"), "token"); !t.empty()) return t;
        for (auto i = j.begin(); i != j.end(); ++i) { if ((!inside && (shelf(i.key()) || i.key() == "horizontalListRenderer")) || i.key() == "tileRenderer" || i.key() == "lockupViewModel" || i.key() == "header") continue; if (std::string t = goesOn(*i, inside, depth + 1); !t.empty()) return t; }
    } else for (const J &x : j) if (std::string t = goesOn(x, inside, depth + 1); !t.empty()) return t;
    return {};
}
void rowsOf(const J &j, std::vector<TubeRow> &rows, int depth = 0) {
    if (depth > 60 || rows.size() >= 60 || !j.is_structured()) return;
    if (j.is_array()) { for (const J &x : j) rowsOf(x, rows, depth + 1); return; }
    for (auto i = j.begin(); i != j.end(); ++i) {
        if (!shelf(i.key())) { rowsOf(*i, rows, depth + 1); continue; }
        TubeRow r; gather(*i, r.items); if (r.items.empty()) continue;
        r.title = words(at(*i, "title")); const J &head = at(*i, { "headerRenderer", "shelfHeaderRenderer" }); if (r.title.empty()) r.title = words(at(head, "title")); if (r.title.empty()) r.title = words(at(head, { "avatarLockup", "avatarLockupRenderer", "title" }));
        r.more = goesOn(*i, true); rows.push_back(std::move(r));
    }
}
}  // namespace

TubePage read(const std::string &json) {
    TubePage p; const J j = J::parse(json, nullptr, false); if (!j.is_object()) return p;
    rowsOf(j, p.rows); if (p.rows.empty()) { TubeRow r; gather(j, r.items); if (!r.items.empty()) p.rows.push_back(std::move(r)); }
    p.more = goesOn(j, false); return p;
}

Answer understand(const std::string &json) {
    Answer a; const J j = J::parse(json, nullptr, false); if (!j.is_object()) return a;
    const J &status = at(j, "playabilityStatus"), &d = at(j, "videoDetails"), &s = at(j, "streamingData"), &micro = at(j, { "microformat", "playerMicroformatRenderer" });
    a.status = str(status, "status"); a.reason = str(status, "reason"); if (const J &e = at(status, { "errorScreen", "playerErrorMessageRenderer" }); e.is_object()) { if (a.reason.empty()) a.reason = words(at(e, "reason")); if (const std::string more = words(at(e, "subreason")); !more.empty() && more != a.reason) a.reason += (a.reason.empty() ? "" : " ") + more; }
    a.id = str(d, "videoId"); a.title = str(d, "title"); a.channel = str(d, "author"); a.channelId = str(d, "channelId"); a.length = std::atof(str(d, "lengthSeconds").c_str()); a.live = yes(d, "isLive") || yes(at(micro, "liveBroadcastDetails"), "isLiveNow");
    a.soon = a.status == "LIVE_STREAM_OFFLINE"; a.hls = str(s, "hlsManifestUrl"); a.sabr = str(s, "serverAbrStreamingUrl"); a.config = str(at(j, { "playerConfig", "mediaCommonConfig", "mediaUstreamerRequestConfig" }), "videoPlaybackUstreamerConfig");
    a.watched = str(at(j, { "playbackTracking", "videostatsWatchtimeUrl" }), "baseUrl"); a.visitor = str(at(j, "responseContext"), "visitorData");
    if (const J &list = at(s, "adaptiveFormats"); list.is_array()) for (const J &x : list) {
        Format f; const std::string mime = str(x, "mimeType"); f.tag = num(x, "itag"); f.width = num(x, "width"); f.height = num(x, "height"); f.fps = num(x, "fps", 30); f.bits = num(x, "bitrate"); f.size = std::atoll(str(x, "contentLength").c_str()); f.url = str(x, "url"); f.modified = str(x, "lastModified"); f.tags = str(x, "xtags");
        const auto is = [&](const char *t) { return mime.find(t) != std::string::npos; }; f.kind = is("vp9") || is("vp09") ? "vp9" : is("avc1") ? "h264" : is("av01") ? "av1" : is("mp4a") ? "aac" : is("opus") ? "opus" : ""; if (f.kind.empty()) continue;
        f.hdr = is("vp9.2") || is("vp09.02") || str(at(x, "colorInfo"), "transferCharacteristics").find("2084") != std::string::npos || str(at(x, "colorInfo"), "transferCharacteristics").find("B67") != std::string::npos;
        f.locked = !str(x, "signatureCipher").empty() || !str(x, "cipher").empty() || f.url.find("&n=") != std::string::npos || f.url.find("?n=") != std::string::npos; const J &track = at(x, "audioTrack"); f.first = !track.is_object() || yes(track, "audioIsDefault"); f.dubbed = yes(track, "isAutoDubbed");
        a.formats.push_back(f);
    }
    if (const J &c = at(j, { "captions", "playerCaptionsTracklistRenderer", "captionTracks" }); c.is_array()) for (const J &x : c) { Answer::Words w{ words(at(x, "name")), str(x, "languageCode"), str(x, "baseUrl"), str(x, "kind") == "asr" }; if (starts(w.url, "/")) w.url = "https://www.youtube.com" + w.url; if (!w.url.empty()) a.words.push_back(w); }
    return a;
}

bool pick(const Answer &a, int height, bool sabr, Format &picture, Format &sound, bool hdr) {
    const auto open = [&](const Format &f) { return sabr ? f.tag > 0 : !f.url.empty() && !f.locked && f.size > 0; }; const Format *p = nullptr, *s = nullptr;
    const auto lines = [](const Format &f) { return std::min(f.width, f.height); };                      // (a tall video has its lines the other way)
    const auto rank = [hdr](const Format &f) { return (f.hdr ? hdr && f.kind == "vp9" ? 8 : 0 : 4) + (f.kind == "vp9" ? 3 : f.kind == "h264" ? 2 : 1); };       // the console's chip takes the first two; AV1 is the processor's
    for (const Format &f : a.formats) {
        if (!open(f)) continue;
        if (f.kind == "aac" || f.kind == "opus") { if (f.dubbed) continue; const auto worth = [](const Format &x) { return (x.first ? 1 << 24 : 0) + (x.kind == "opus" ? x.bits * 5 / 4 : x.bits); }; if (!s || worth(f) > worth(*s)) s = &f; continue; }
        if (lines(f) <= 0 || lines(f) > std::max(height, 144) || (sabr && f.kind == "av1") || (f.kind == "av1" && lines(f) > 1440)) continue;
        if (!p || lines(f) > lines(*p) || (lines(f) == lines(*p) && (f.fps > p->fps || (f.fps == p->fps && (rank(f) > rank(*p) || (rank(f) == rank(*p) && f.bits > p->bits)))))) p = &f;
    }
    if (!p || !s) return false;
    picture = *p; sound = *s; return true;
}

std::vector<TubeSkip> skips(const std::string &json, const std::string &id) {
    std::vector<TubeSkip> out; const J j = J::parse(json, nullptr, false); if (!j.is_array()) return out;
    for (const J &v : j) if (str(v, "videoID") == id) if (const J &all = at(v, "segments"); all.is_array()) for (const J &s : all) {
        const J &t = at(s, "segment"); const std::string kind = str(s, "category"), what = str(s, "actionType"); if (!t.is_array() || t.size() != 2 || !t[0].is_number() || !t[1].is_number()) continue;
        const double from = t[0].get<double>(), to = t[1].get<double>(); if (kind == "poi_highlight") { if (from > 1) out.push_back({ from, from, kind, false }); continue; }
        if ((!what.empty() && what != "skip") || from < 0 || to - from < .5 || kind == "filler") continue;
        out.push_back({ from, to, kind, kind != "intro" && kind != "outro" });
    }
    std::sort(out.begin(), out.end(), [](const TubeSkip &a, const TubeSkip &b) { return a.from < b.from; }); return out;
}
std::string titleFrom(const std::string &json, const std::string &id) {
    const J j = J::parse(json, nullptr, false); const J &all = at(j, { id.c_str(), "titles" }); if (!all.is_array()) return {};
    for (const J &t : all) { if (yes(t, "original")) return {}; if (!yes(t, "locked") && num(t, "votes") < 0) continue; std::string s = str(t, "title"), out; for (size_t i = 0; i < s.size(); ++i) { if (s[i] == '>' && i + 1 < s.size() && s[i + 1] != ' ' && (i == 0 || s[i - 1] == ' ')) continue; out += s[i]; } return out; }     // (">" before a word: leave it as it is)
    return {};
}

// (what follows is read out of scripts as text, never run; after PStube's tv_oauth.cpp, GPL-3.0)
namespace {
bool letter(char c) { return std::isalnum(uint8_t(c)) || c == '_' || c == '$'; }
void blanks(const std::string &s, size_t &p) { while (p < s.size() && std::isspace(uint8_t(s[p]))) ++p; }
bool quoted(const std::string &s, size_t &p, std::string &out) {         // "..." or '...', with what stands for a letter put right
    out.clear(); if (p >= s.size() || (s[p] != '"' && s[p] != '\'')) return false;
    for (const char end = s[p++]; p < s.size() && out.size() < 8192;) {
        char c = s[p++]; if (c == end) return true;
        if (c == '\\') { if (p >= s.size()) return false; c = s[p++]; if (c == 'u' || c == 'x') { const size_t n = c == 'u' ? 4 : 2; if (p + n > s.size()) return false; const long v = std::strtol(s.substr(p, n).c_str(), nullptr, 16); p += n; if (v < 32 || v > 126) return false; c = char(v); } }
        if (uint8_t(c) < 32) return false;
        out += c;
    }
    return false;
}
bool plain(const std::string &s, const char *also) { return !s.empty() && s.size() <= 512 && std::all_of(s.begin(), s.end(), [&](char c) { return std::isalnum(uint8_t(c)) || std::strchr(also, c); }); }
bool pair(const std::string &s, const char *name, bool any, std::string &id, std::string &secret) {             // name: "....apps.googleusercontent.com", next: "..."
    static const std::string end = ".apps.googleusercontent.com";
    for (size_t at = 0, n = std::strlen(name); (at = s.find(name, at)) != std::string::npos; at += n) {
        size_t p = at + n; if (at && letter(s[at - 1])) continue;
        if (p < s.size() && (s[p] == '"' || s[p] == '\'')) ++p;
        blanks(s, p); if (p >= s.size() || s[p++] != ':') continue;
        std::string a, key, b; blanks(s, p); if (!quoted(s, p, a) || a.size() <= end.size() || a.compare(a.size() - end.size(), end.size(), end) != 0 || !plain(a, "-_.")) continue;
        blanks(s, p); if (p >= s.size() || s[p++] != ',') continue;
        blanks(s, p); if (p < s.size() && (s[p] == '"' || s[p] == '\'')) { if (!quoted(s, p, key)) continue; } else while (p < s.size() && letter(s[p])) key += s[p++];
        blanks(s, p); if (key.empty() || (!any && key != "client_secret") || p >= s.size() || s[p++] != ':') continue;
        blanks(s, p); if (!quoted(s, p, b) || !plain(b, "-_")) continue;
        id = a; secret = b; return true;
    }
    return false;
}
}  // namespace
bool television(const std::string &s, std::string &id, std::string &secret) { return pair(s, "clientId", true, id, secret) || pair(s, "client_id", false, id, secret); }
std::vector<std::string> scripts(const std::string &page) {
    std::vector<std::string> out; const auto add = [&](std::string u, bool first) {
        for (size_t p; (p = u.find("&amp;")) != std::string::npos;) u.replace(p, 5, "&");
        for (const char *front : { "https://www.youtube.com", "//www.youtube.com" }) if (u.compare(0, std::strlen(front), front) == 0) u.erase(0, std::strlen(front));
        if (u.compare(0, 3, "/s/") != 0 || u.size() > 8192 || u.find_first_of("\r\n\t \\#") != std::string::npos || u.find("..") != std::string::npos) return;
        if (u.find("/kabuki/") == std::string::npos && u.find("/tv/") == std::string::npos && u.find("ytlr") == std::string::npos && u.find("kabuki.") == std::string::npos && u.find("m=base") == std::string::npos && u.find("m=main") == std::string::npos) return;
        if (out.size() < 8 && std::find(out.begin(), out.end(), u) == out.end()) out.insert(first ? out.begin() : out.end(), u);
    };
    for (size_t p = 0; (p = page.find("<script", p)) != std::string::npos;) { const size_t e = page.find('>', p); if (e == std::string::npos) break; const std::string tag = page.substr(p, e - p); p = e; if (size_t q = tag.find("src="); q != std::string::npos) { std::string u; q += 4; if (quoted(tag, q, u)) add(u, tag.find("base-js") != std::string::npos); } }
    // others stand in the page's or a script's own text
    for (const char *mark : { "/s/_/", "\\/s\\/_\\/", "/s/player", "\\u002fs\\u002f_" }) for (size_t p = 0; (p = page.find(mark, p)) != std::string::npos; ++p) { size_t q = page.find_last_of("\"'", p); std::string u; if (q != std::string::npos && p - q < 64 && quoted(page, q, u)) add(u, u.find("m=base") != std::string::npos || u.find("m=main") != std::string::npos); }
    return out;
}

}  // namespace vey::tube
