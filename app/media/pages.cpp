// The pages of Jellyfin and Plex: signing in, going through films and series, and the film itself.
#include <algorithm>
#include <cmath>

#include "../../ps5/src/platform.h"
#include "../app.h"
#include "../ui_icons.h"
#include "../../external/qrcodegen/qrcodegen.hpp"

namespace vey {

namespace {
constexpr float W = 1920, H = 1080;
std::string clock(double seconds) { const int s = std::max(0, int(seconds)); char t[24]; if (s >= 3600) std::snprintf(t, sizeof(t), "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else std::snprintf(t, sizeof(t), "%d:%02d", s / 60, s % 60); return t; }
struct Grid { int columns; float w, h, gap, row; };
Grid gridFor(const std::vector<MediaItem> &items) { const auto wide = std::count_if(items.begin(), items.end(), [](const MediaItem &m) { return m.wide; }); return size_t(wide) * 2 > items.size() ? Grid{ 5, 330, 186, 28, 268 } : Grid{ 7, 200, 300, 34, 376 }; }
}  // namespace

void App::openMedia(MediaLibrary::Kind kind) {
    mediaKind_ = kind; mediaPicked_ = 0; mediaScroll_ = 0; mediaNumber_ = -1; typing_ = Typing::Nothing; mediaChosen_ = false; places_.clear(); media.open(kind, dataFolder + "/media"); mediaView_ = media.view(); go(Page::Media);
}

// ---- the pad

void App::mediaPress(uint32_t b, int dx, int dy) {
    const MediaLibrary::View &v = mediaView_; const int n = int(v.items.size());
    if (v.signIn) {
        if (b == PAD_CIRCLE) { if (!v.code.empty() && mediaKind_ == MediaLibrary::Kind::Jellyfin) media.search(); else if (!media.back()) go(Page::Stream); return; }
        if (mediaKind_ == MediaLibrary::Kind::Plex) { if (b == PAD_CROSS && v.code.empty() && !v.busy) media.signIn(""); return; }
        if (!v.code.empty() || v.busy) return;
        const int rows = int(v.found.size()) + 1; if (dy) signRow_ = std::clamp(signRow_ + dy, 0, rows - 1); signRow_ = std::min(signRow_, rows - 1);
        if (b == PAD_SQUARE) media.search();
        if (b == PAD_CROSS) { if (signRow_ < rows - 1) media.signIn(v.found[size_t(signRow_)].url); else type(Typing::Server, set.server); }
        return;
    }
    if (mediaChosen_) {
        const bool two = chosenItem_.resume > 5;
        if (b == PAD_CIRCLE) mediaChosen_ = false;
        if (dx && two) mediaStart_ = dx > 0;
        if (b == PAD_CROSS) { mediaChosen_ = false; startFilm(chosenItem_, !two || mediaStart_); }
        return;
    }
    if (b == PAD_CIRCLE) { if (media.back()) { if (!places_.empty()) { mediaPicked_ = places_.back(); places_.pop_back(); mediaScroll_ = -1; } } else go(Page::Stream); return; }
    if (b == PAD_SQUARE || (b == PAD_CROSS && !n)) { media.again(); return; }
    if (b == PAD_R3 && mediaKind_ != MediaLibrary::Kind::Files) { type(Typing::Media, ""); return; }
    if (!n) return;
    const int c = gridFor(v.items).columns;
    if (dx) mediaPicked_ = std::clamp(mediaPicked_ + dx, 0, n - 1);
    if (dy > 0 && mediaPicked_ / c < (n - 1) / c) mediaPicked_ = std::min(mediaPicked_ + c, n - 1);
    if (dy < 0 && mediaPicked_ >= c) mediaPicked_ -= c;
    if (b == PAD_CROSS) {
        const MediaItem &m = v.items[size_t(mediaPicked_)];
        if (m.kind == MediaItem::Video) { chosenItem_ = m; mediaChosen_ = true; mediaStart_ = false; return; }
        if (m.kind == MediaItem::Folder && m.level != "server") places_.push_back(mediaPicked_); else places_.clear();
        const int item = mediaPicked_; mediaPicked_ = 0; mediaScroll_ = 0; signRow_ = 0; media.enter(item);
    }
}

void App::startFilm(const MediaItem &item, bool fromStart) {
    MediaSource s; if (!media.play(item, fromStart, s)) return;
    tubeFilm_ = tubeLive_ = false; wordsShown_ = 0; film_ = item; filmTold_ = false; osd_ = 4; seekWanted_ = -1; player.open(s.url, s.headers, s.start); filmStarted = true; go(Page::Film);
}
void App::leaveFilm() { media.stop(); player.close(); go(Page::Media); mediaPlaceKept_ = true; media.again(); }

void App::filmPress(uint32_t b, int dx, int dy) {
    if (tubeFilm_ && tubeFilmPress(b, dx, dy)) return;
    const Player::State s = player.state();
    if (b == PAD_CIRCLE || (s == Player::State::Failed && b == PAD_CROSS)) { leaveFilm(); return; }
    if (s != Player::State::Playing && s != Player::State::Ended) return;
    const double at = player.position(); const bool hidden = osd_ <= 0; osd_ = 4; (void)hidden;
    if (b == PAD_CROSS) {
        if (skipTo_ > 0) { player.seek(skipTo_); return; }
        if (MediaItem n; nextOffered_ && !tubeFilm_ && media.next(n)) { startFilm(n, true); return; }
        if (TubeItem n; nextOffered_ && tubeFilm_ && site_->next(n)) { startTube(n, -1); return; }
        player.pause(!player.paused()); return;
    }
    if (dx || b == PAD_L1 || b == PAD_R1) { seekWanted_ = std::max(0., (seekWanted_ >= 0 ? seekWanted_ : at) + (dx ? dx * 10. : b == PAD_L1 ? -60. : 60.)); if (player.duration() > 0) seekWanted_ = std::min(seekWanted_, player.duration() - 2); seekSoon_ = .35f; }
    if (b == PAD_SQUARE) { const int n = int(player.sounds().size()); if (n > 1) player.setSound((player.sound() + 1) % n); }
    if (b == PAD_TRIANGLE) { const int n = int(player.subtitles().size()); if (n) player.setSubtitle(player.subtitle() + 1 >= n ? -1 : player.subtitle() + 1); }
    if (b == PAD_R3) { set.words = (set.words + 1) % 4; wordsShown_ = 3; save(); }
    if (b == PAD_OPTIONS) { set.smooth = !set.smooth; save(); }
    if (dy && player.surround()) { set.speakers = (set.speakers + dy + 3) % 3; save(); }
}

// ---- time

void App::mediaUpdate(float dt) {
    wordsShown_ -= dt;
    if (page == Page::Film && tubeFilm_) { osd_ -= dt; tubeFilmUpdate(dt); return; }
    if (page == Page::Film) {
        osd_ -= dt; const Player::State s = player.state(); const double at = player.position(), all = player.duration();
        for (const auto &x : media.takeSubtitles()) player.addSubtitle(x.first, x.second);
        if (seekWanted_ >= 0 && (seekSoon_ -= dt) <= 0) { player.seek(seekWanted_); seekWanted_ = -1; }
        if (s == Player::State::Playing && !player.waiting()) media.progress(at, all, player.paused());
        skipTo_ = 0; bool credits = false; for (const MediaPart &p : media.parts()) if (at >= p.from && at < p.to - 1) { if (p.intro) skipTo_ = p.to; else credits = true; }
        MediaItem n; nextOffered_ = (credits || (all > 120 && at > all - 25)) && media.next(n);
        if (skipTo_ > 0 || nextOffered_ || player.paused() || player.waiting()) osd_ = std::max(osd_, .2f);
        if (s == Player::State::Ended && !filmTold_) { filmTold_ = true; media.progress(all, all, false, true); if (media.next(n)) startFilm(n, true); else leaveFilm(); }
        return;
    }
    mediaView_ = media.view(); const int n = int(mediaView_.items.size());
    if (mediaNumber_ != mediaView_.number && n) { mediaNumber_ = mediaView_.number; if (!mediaPlaceKept_ && places_.empty() && mediaScroll_ >= 0) mediaPicked_ = std::min(mediaPicked_, n - 1); mediaPlaceKept_ = false; }
    if (!n) return;
    mediaPicked_ = std::clamp(mediaPicked_, 0, n - 1); const Grid g = gridFor(mediaView_.items); const float target = float(std::max(0, std::min(mediaPicked_ / g.columns, (n - 1) / g.columns - (g.columns == 5 ? 2 : 1))));
    if (mediaScroll_ < 0) mediaScroll_ = target;
    mediaScroll_ += (target - mediaScroll_) * (1.f - std::exp(-dt * 14.f)); if (std::fabs(target - mediaScroll_) < .002f) mediaScroll_ = target;
    const int from = std::max(0, int(mediaScroll_)) * g.columns;
    for (int i = std::min(n, from + (g.columns == 5 ? 4 : 3) * g.columns) - 1; i >= from; --i) {
        const std::string &file = mediaView_.items[size_t(i)].pictureFile; if (file.empty()) continue;
        if (file[0] == '/') coversWanted.push_back("file:" + file); else media.want(i);
    }
}

// ---- pictures

// a poster or a still, cut out of the square picture it lies in
bool App::poster(const MediaItem &m, float x, float y, float w, float h, float radius, float a) {
    const auto l = coverLayer.find("file:" + m.pictureFile); if (m.pictureFile.empty() || l == coverLayer.end()) return false;
    const float shape = w / h, tall[4] = { .5f - shape / 2, 0, .5f + shape / 2, 1 }, wide[4] = { 0, 0, 1, 1 / shape }; ui.picture(Cover, x, y, w, h, float(l->second), rgb(0xffffff, a), radius, shape < 1 ? tall : wide); return true;
}

void App::drawMedia() {
    const Theme &c = th(); const MediaLibrary::View &v = mediaView_; const bool plex = mediaKind_ == MediaLibrary::Kind::Plex, own = mediaKind_ == MediaLibrary::Kind::Files; backdrop(.68f); top();
    if (typing()) { drawKeys(); return; }
    if (v.signIn) { drawSignIn(); return; }
    std::string path = plex ? "Plex" : own ? t(tr::ownFilms) : "Jellyfin"; for (size_t i = 0; i < v.path.size(); ++i) if (!v.path[i].empty()) path += "  ›  " + v.path[i];
    ui.text(cut(path, { c.head, 36 * c.headScale, c.heading }, W - 192), 96, 112, { c.head, 36 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    const int n = int(v.items.size());
    if (!n || v.message) {
        ui.wrap(v.message || !own || v.busy ? std::string(t(v.message ? *v.message : v.busy ? tr::mediaWait : tr::mediaEmpty)) : std::string(t(tr::mediaEmpty)) + ".\n" + t(tr::ownFilmsHow) + " " + dataFolder + "/films", W / 2, H / 2 - 40, 1200, { c.strong, 32, v.message ? c.accent2 : c.heading }, Align::Center, 3);
        if (!n) { hints({ { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58); return; }
    }
    const Grid g = gridFor(v.items); const float left = (W - float(g.columns) * g.w - float(g.columns - 1) * g.gap) / 2, first = 182, r = 14 * c.round;
    if (!v.message) for (int i = 0; i < n; ++i) {
        const float y = first + (float(i / g.columns) - mediaScroll_) * g.row, x = left + float(i % g.columns) * (g.w + g.gap); if (y < -g.h || y > 900) continue;
        const float a = std::clamp(std::min((y + 60) / 180, (930 - y) / 110), 0.f, 1.f); if (a <= 0) continue;
        const MediaItem &m = v.items[size_t(i)]; const bool on = i == mediaPicked_; const float grow = on ? 8 : 0, px = x - grow, py = y - grow, pw = g.w + 2 * grow, ph = g.h + 2 * grow;
        if (on) ui.glow(px, py, pw, ph, c.accent.alpha((.65f + .1f * std::sin(glowTime_ * 3.f)) * a), r, 22, 5);
        ui.fill(px, py, pw, ph, c.surfaceDeep.alpha(.95f * a), r);
        const bool seen = poster(m, px, py, pw, ph, r, a), named = !seen && (m.pictureFile.empty() || m.wide);
        if (!seen) { ui.icon(m.kind == MediaItem::Video ? icon::play : m.kind == MediaItem::AddServer ? icon::search : m.kind == MediaItem::SignOut ? icon::power : icon::folder, x + g.w / 2 - 30, y + g.h * (named ? .3f : .5f) - 30, 60, (on ? c.accent2 : c.dim).alpha(a)); if (named) ui.wrap(m.label(set.language), x + g.w / 2, y + g.h * .3f + 44, g.w - 28, { c.strong, 21, c.text.alpha(a) }, Align::Center, 2); }
        const double done = m.duration > 0 ? std::min(1., m.resume / m.duration) : 0; if (done > .01) { ui.fill(px + 10, py + ph - 14, pw - 20, 6, rgb(0, .65f * a), 3); ui.fill(px + 10, py + ph - 14, (pw - 20) * float(done), 6, c.accent.alpha(a), 3); }
        if (m.played) { ui.fill(px + pw - 42, py + 10, 32, 32, c.accent.alpha(.95f * a), 16); ui.icon(icon::check, px + pw - 36, py + 16, 20, c.accentInk.alpha(a)); }
        ui.line(px, py, pw, ph, on ? c.accent.alpha(a) : c.border.alpha(a), r, on ? 3.5f : 1.3f);
        if (!named) { const Ui::Style s{ on ? c.strong : c.body, 19, (on ? c.heading : c.text).alpha(a), c.bg.alpha(.7f * a), 2 }; ui.text(cut(m.label(set.language), s, g.w), x + g.w / 2, y + g.h + 14, s, Align::Center); if (!m.sub.empty()) { const Ui::Style s2{ c.body, 16, c.label.alpha(a) }; ui.text(cut(m.sub, s2, g.w), x + g.w / 2, y + g.h + 40, s2, Align::Center); } }
    }
    const MediaItem &m = v.items[size_t(mediaPicked_)]; ui.shape(FillDown, 0, H - 200, W, 200, c.bg.alpha(0), c.bg.alpha(.96f));
    if (!v.message) ui.fit(m.label(set.language) + (m.sub.empty() ? "" : "   ·   " + m.sub), W / 2, H - 108, 1600, { c.strong, 27, c.heading }, Align::Center);
    if (mediaChosen_) { drawFilmChoice(); return; }
    std::vector<Hint> all{ { "×", t(m.kind == MediaItem::Video ? tr::mediaPlay : tr::choose) } }; if (!own) all.push_back({ "R3", t(tr::tubeSearch) }); all.push_back({ "□", t(tr::again) }); all.push_back({ "○", t(tr::back) }); hints(all, H - 58);
}

void App::drawFilmChoice() {
    const Theme &c = th(); const MediaItem &m = chosenItem_; const float w = 1240, h = 560, x = (W - w) / 2, y = (H - h) / 2 - 20, r = 22 * c.round, ph = m.wide ? 214 : 400, pw = m.wide ? 380 : 267, tx = x + 48 + pw + 44, tw = w - pw - 140;
    ui.fill(0, 0, W, H, rgb(0, .66f)); ui.fill(x, y, w, h, c.surfaceDeep.alpha(.98f), r); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), r, 1.8f);
    ui.fill(x + 48, y + 44, pw, ph, c.surface, 14 * c.round); if (!poster(m, x + 48, y + 44, pw, ph, 14 * c.round, 1)) ui.icon(icon::play, x + 48 + pw / 2 - 36, y + 44 + ph / 2 - 36, 72, c.dim);
    float ty = y + 46; ty += ui.wrap(m.title, tx, ty, tw, { c.strong, 34, c.heading }, Align::Left, 2) + 8; if (!m.sub.empty()) { ui.fit(m.sub, tx, ty, tw, { c.body, 21, c.accent2 }); ty += 44; }
    if (!m.overview.empty()) ui.wrap(m.overview, tx, ty, tw, { c.body, 20, c.text }, Align::Left, std::max(2, int((y + h - 130 - ty) / 25)));
    if (m.resume > 5) { primary(W / 2 - 370, y + h - 88, 350, 58, std::string(t(tr::mediaGoOn)) + " " + clock(m.resume), !mediaStart_); primary(W / 2 + 20, y + h - 88, 350, 58, t(tr::mediaStart), mediaStart_); } else primary(W / 2 - 170, y + h - 88, 340, 58, t(tr::mediaPlay), true);
    hints({ { "×", t(tr::mediaPlay) }, { "○", t(tr::back) } }, H - 58);
}

// how to sign in somewhere on a phone: the page, the code, and a picture for the phone's camera when there is a page to open
void App::drawCode(float mid, float y, float w, const Text &how, const std::string &address, const std::string &code, const std::string &link) {
    const Theme &c = th(); float left = mid - w / 2, room = w;
    if (!link.empty()) {
        if (qrText_ != link) { qrText_ = link; qr_.clear(); try { const qrcodegen::QrCode q = qrcodegen::QrCode::encodeBinary(std::vector<uint8_t>(link.begin(), link.end()), qrcodegen::QrCode::Ecc::MEDIUM); for (int r = 0; r < q.getSize(); ++r) { qr_.emplace_back(); for (int i = 0; i < q.getSize(); ++i) qr_.back() += q.getModule(i, r) ? '1' : '0'; } } catch (const std::exception &) { qr_.clear(); } }
        if (const int n = int(qr_.size()); n) {        // (dark on white with a white edge of four, in every theme: that is what cameras look for)
            const float dot = std::floor(312.f / float(n + 8)), side = dot * float(n + 8), x0 = std::floor(left) + 4, y0 = std::floor(y); ui.fill(x0, y0, side, side, rgb(0xffffff));
            for (int r = 0; r < n; ++r) for (int i = 0; i < n;) { int to = i; while (to < n && qr_[size_t(r)][size_t(to)] == qr_[size_t(r)][size_t(i)]) ++to; if (qr_[size_t(r)][size_t(i)] == '1') ui.fill(x0 + dot * float(i + 4), y0 + dot * float(r + 4), dot * float(to - i), dot, rgb(0)); i = to; }
            ui.fit(t(tr::signScan), x0 + side / 2, y0 + side + 14, side + 30, { c.body, 19, c.label }, Align::Center); left += side + 50; room -= side + 50;
        }
    }
    const float at = left + room / 2; const float th1 = ui.wrap(t(how), at, y + 14, room, { c.body, 25, c.text }, Align::Center, 3);
    ui.fit(address, at, y + 42 + th1, room, { c.strong, 36, c.accent2 }, Align::Center); ui.fit(code, at, y + 118 + th1, room, { MonoBold, 84, c.heading }, Align::Center);
}

void App::drawSignIn() {
    const Theme &c = th(); const MediaLibrary::View &v = mediaView_; const bool plex = mediaKind_ == MediaLibrary::Kind::Plex; const float w = 1060, x = (W - w) / 2, r = 22 * c.round;
    const bool list = !plex && v.code.empty() && !v.busy; const int rows = int(v.found.size()) + 1; const float h = list ? 286 + float(rows) * 84 : 470, y = (H - h) / 2 - 10;
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.96f), r); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), r, 1.8f); ui.fit(plex ? "Plex" : "Jellyfin", W / 2, y + 36, w - 80, { c.head, 46 * c.headScale, c.heading, { 0, 0, 0, 0 }, 0, c.headCaps }, Align::Center);
    if (!v.code.empty()) {
        std::string spaced; for (const char ch : v.code) spaced += (spaced.empty() ? "" : " ") + std::string(1, ch); drawCode(W / 2, y + 122, w - 100, plex ? tr::mediaPlexHow : tr::mediaQuickHow, v.address, spaced, plex ? "https://" + v.address : "");
    } else if (v.busy) ui.fit(t(tr::mediaWait), W / 2, y + 210, w - 80, { c.strong, 30, c.text }, Align::Center);
    else if (plex) { if (v.message) ui.wrap(t(*v.message), W / 2, y + 180, w - 120, { c.strong, 28, c.accent2 }, Align::Center, 3); primary(W / 2 - 170, y + h - 100, 340, 58, t(tr::again), true); }
    else {
        ui.fit(t(tr::mediaFind), W / 2, y + 112, w - 80, { c.strong, 28, c.text }, Align::Center);
        ui.wrap(t(v.message ? *v.message : v.searching ? tr::mediaSearching : v.found.empty() ? tr::mediaNone : tr::mediaHint), W / 2, y + 162, w - 120, { c.body, 22, v.message ? c.accent2 : c.label }, Align::Center, 2);
        for (int i = 0; i < rows; ++i) {
            const float ry = y + 240 + float(i) * 84; const bool on = i == std::min(signRow_, rows - 1), own = i == rows - 1; ui.fill(x + 60, ry, w - 120, 70, c.accent.alpha(on ? .24f : .07f), 14 * c.round); ui.line(x + 60, ry, w - 120, 70, on ? c.accent : c.border, 14 * c.round, on ? 2.6f : 1.3f);
            ui.icon(own ? icon::globe : icon::tv, x + 84, ry + 18, 34, on ? c.accent2 : c.dim); ui.fit(own ? t(tr::mediaType) : v.found[size_t(i)].name, x + 140, ry + 21, 420, { c.strong, 24, c.text }); if (!own) ui.fit(v.found[size_t(i)].url, x + 580, ry + 24, w - 660, { Mono, 19, c.label });
        }
    }
    if (list) hints({ { "×", t(tr::choose) }, { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58); else hints({ { "○", t(tr::back) } }, H - 58);
}

void App::drawFilm() {
    const Theme &c = th(); ui.fill(0, 0, W, H, rgb(0)); const Player::State s = player.state();
    if (s == Player::State::Failed) {
        backdrop(.62f); top(); const float w = 1100, h = 330, x = (W - w) / 2, y = (H - h) / 2; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
        ui.icon(icon::tv, W / 2 - 40, y + 36, 80, c.accent2); ui.fit(t(tr::filmFailed), W / 2, y + 136, w - 80, { c.strong, 32, c.heading }, Align::Center); ui.wrap(player.error(), W / 2, y + 196, w - 120, { c.body, 22, c.label }, Align::Center, 3); hints({ { "×", t(tr::back) } }, H - 62); return;
    }
    if (filmPicture) { const float room = W - chatWidth(); float w = H * filmAspect, h = H; if (w > room) { w = room; h = room / filmAspect; } ui.picture(PictureB, (room - w) / 2, (H - h) / 2, w, h, 1); }
    const float shown = std::clamp(osd_ * 3.f, 0.f, 1.f); std::string line = player.line();
    if (line.empty() && wordsShown_ > 0) {             // R3 while nothing is said: the size is shown all the same, and why there may be no text
        line = std::string(t(tr::filmWords)) + ":  " + std::to_string(set.words + 1) + " / 4"; if (player.subtitles().empty()) line += std::string("\n") + t(tr::filmNoText); else if (player.subtitle() < 0) line += std::string("\n") + t(tr::filmText) + ":  " + t(tr::off);
    }
    if (!line.empty()) {                               // subtitles: from the last line up
        const Ui::Style st{ Bold, (const float[]){ 36, 44, 54, 66 }[set.words], rgb(0xffffff), rgb(0, .95f), 5 }; std::vector<std::string> lines; for (size_t at = 0; at <= line.size();) { const size_t end = std::min(line.find('\n', at), line.size()); lines.push_back(line.substr(at, end - at)); at = end + 1; }
        float y = H - 72 - shown * 170; for (size_t i = lines.size(); i-- > 0;) { const float h = ui.wrap(lines[i], 0, 0, W - 320, st, Align::Center, 0, true); y -= h; ui.wrap(lines[i], W / 2, y, W - 320, st, Align::Center); }
    }
    if (!filmPicture || player.waiting()) ui.wrap(t(tubeLive_ && twitch.waits() ? tr::twitchWaits : tr::filmWaiting), (W - chatWidth()) / 2, H / 2 - 20, 1200, { c.strong, 32, rgb(0xffffff), rgb(0, .9f), 4 }, Align::Center, 3);
    if (skipTo_ > 0 || nextOffered_) { MediaItem n; const std::string words = skipTo_ > 0 ? t(tr::filmSkip) : tubeFilm_ ? tubeNextTitle() : media.next(n) ? std::string(t(tr::filmNext)) + ":  " + n.title : ""; const float w = std::min(760.f, ui.width(words, { c.strong, 23 }) + 130); primary(W - w - 80, H - 300, w, 62, words, true); button("×", W - w - 62, H - 283, 28); }
    if (shown <= 0) return;
    const float right = W - chatWidth();
    const double at = seekWanted_ >= 0 ? seekWanted_ : player.position(), all = player.duration(); const Player::Info info = player.info();
    ui.shape(FillDown, 0, 0, W, 170, rgb(0, .8f * shown), rgb(0, 0)); ui.shape(FillDown, 0, H - 260, W, 260, rgb(0, 0), rgb(0, .88f * shown));
    ui.fit(film_.title, 80, 44, 1200, { c.strong, 36, rgb(0xffffff, shown) }); if (!film_.sub.empty()) ui.fit(film_.sub, 80, 94, 1200, { c.body, 21, rgb(0xffffff, .75f * shown) });
    const std::string kind = std::to_string(info.width) + " × " + std::to_string(info.height) + (info.hdr ? " HDR" : "") + "  " + info.video, fps = info.rate > 0 ? std::to_string(int(info.rate + .5)) + (filmGenerating ? " → " + std::to_string(int(std::min(info.rate * 2, refresh) + .5)) : "") + " fps" : "";
    ui.text(kind, right - 80, 48, { c.body, 21, rgb(0xffffff, .8f * shown) }, Align::Right); ui.text(fps, right - 80, 80, { c.strong, 23, (filmGenerating ? c.accent2 : rgb(0xffffff)).alpha(shown) }, Align::Right);
    const float x = 80, w = right - 160, y = H - 150; if (!tubeLive_) { ui.fill(x, y, w, 10, rgb(0xffffff, .25f * shown), 5); const float part = all > 0 ? float(std::clamp(at / all, 0., 1.)) : 0; ui.shape(FillRight, x, y, std::max(10.f, w * part), 10, c.g0.alpha(shown), c.g1.alpha(shown), 5); ui.fill(x + w * part - 11, y - 6, 22, 22, rgb(0xffffff, shown), 11); }
    if (tubeFilm_ && all > 0) for (const TubeSkip &p : site_->skips()) ui.fill(x + w * float(p.from / all), y, std::max(5.f, w * float((p.to - p.from) / all)), 10, (p.kind == "sponsor" ? rgb(0x00d400) : p.kind == "selfpromo" ? rgb(0xffff00) : p.kind == "interaction" ? rgb(0xcc00ff) : p.kind == "intro" ? rgb(0x00ffff) : p.kind == "outro" ? rgb(0x0202ed) : p.kind == "poi_highlight" ? rgb(0xff1684) : rgb(0xff9900)).alpha(.8f * shown), 3);
    if (!tubeFilm_) for (const MediaPart &p : media.parts()) if (all > 0) ui.fill(x + w * float(p.from / all), y, w * float((p.to - p.from) / all), 10, rgb(0xffffff, .22f * shown), 4);
    if (!tubeLive_) ui.text(clock(at), x, y - 44, { c.strong, 25, rgb(0xffffff, shown) });
    ui.text(tubeFilm_ && all <= 0 ? "LIVE" : clock(all), x + w, y - 44, { c.body, 25, rgb(0xffffff, .8f * shown) }, Align::Right); if (player.paused()) ui.text(t(tr::filmPause), right / 2, y - 46, { c.strong, 27, rgb(0xffffff, shown) }, Align::Center);
    const std::vector<std::string> sounds = player.sounds(), texts = player.subtitles(); const int a = player.sound(), u = player.subtitle(); std::string sound = t(tr::filmSound), text = t(tr::filmText);
    if (a >= 0 && a < int(sounds.size())) sound += ": " + sounds[size_t(a)]; text += std::string(": ") + (u >= 0 && u < int(texts.size()) ? texts[size_t(u)] : t(tr::off)); const Ui::Style s2{ c.body, 19, c.text }; sound = cut(sound, s2, 330); text = cut(text, s2, 330);
    std::vector<Hint> list{ { "×", t(player.paused() ? tr::mediaPlay : tr::filmPause) } }; if (sounds.size() > 1) list.push_back({ "□", sound.c_str() }); if (!texts.empty()) list.push_back({ "△", text.c_str() }); if (!texts.empty()) list.push_back({ "R3", t(tr::filmWords) }); if (player.surround()) list.push_back({ "+", t(set.speakers == 0 ? tr::soundStereo : set.speakers == 1 ? tr::soundWide : tr::soundHead) }); if (tubeFilm_) { if (TubeItem n; site_->next(n)) list.push_back({ "□", t(tr::tubeNext) }); } list.push_back({ "≡", t(tubeFilm_ ? tr::tubeMenu : set.smooth ? tr::framesHintOn : tr::framesHintOff) }); list.push_back({ "○", t(tr::filmStop) }); if (!tubeFilm_ || !tubeOver_) hints(list, H - 76);
}

}  // namespace vey
