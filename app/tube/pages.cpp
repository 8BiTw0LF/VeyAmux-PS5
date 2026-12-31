// YouTube's and Twitch's pages: the menu on the left, the rows of videos beside it, and what is special about a video while it plays (the rest is media/pages.cpp).
#include <algorithm>
#include <cmath>

#include "../../ps5/src/platform.h"
#include "../app.h"
#include "../ui_icons.h"

namespace vey {

namespace {
constexpr float W = 1920, H = 1080, kLeft = 384, kCardW = 342, kCardH = 192, kGap = 24, kLine = 318, kTop = 176;
constexpr int kWide = 4, kHeights[] = { 720, 1080, 1440, 2160 };
struct Row { const Text *name; uint32_t icon; };
const Row kTwitch[Twitch::Places] = { { &tr::tubeSearch, icon::search }, { &tr::twitchFollowed, icon::check }, { &tr::tubeLive, icon::waves }, { &tr::twitchCategories, icon::gamepad }, { &tr::settings, icon::system }, { &tr::tubeIn, icon::power } };
const Row kMenu[YouTube::Places] = { { &tr::tubeSearch, icon::search }, { &tr::tubeHome, icon::home }, { &tr::tubeSubs, icon::tv }, { &tr::tubeHistory, icon::reset }, { &tr::tubeLists, icon::folder }, { &tr::tubeLiked, icon::check }, { &tr::tubeGaming, icon::gamepad },
    { &tr::tubeMusic, icon::music }, { &tr::tubeNews, icon::globe }, { &tr::tubeLive, icon::waves }, { &tr::tubeQueue, icon::play }, { &tr::settings, icon::system }, { &tr::tubeIn, icon::power } };
bool grid(const Site::View &v) { return v.rows.size() == 1 && v.rows[0].title.empty() && !v.rows[0].name; }
int linesOf(const Site::View &v) { return grid(v) ? (int(v.rows[0].items.size()) + kWide - 1) / kWide : int(v.rows.size()); }
std::string lines(int height) { return height == 2160 ? "4K" : std::to_string(height) + "p"; }
int step(int height, int by) { const int n = int(std::size(kHeights)), i = int(std::find(kHeights, kHeights + n, height) - kHeights); return kHeights[(i % n + by + n) % n]; }
}  // namespace

void App::tubeWishes() { YouTube::Wish w; w.height = set.tubeHeight; w.skip = set.tubeSkip > 0; w.all = set.tubeSkip > 1; w.titles = set.tubeTitles; w.shorts = set.tubeShorts; w.unseen = set.tubeUnseen; w.hdr = hdrShown; tube.wants(w, set.language); twitch.wants(set.tubeHeight, set.twitchOwn, set.twitchChat, set.language); }
void App::openTube(bool other) {
    tubeWishes(); typing_ = Typing::Nothing; Site *const to = other ? static_cast<Site *>(&twitch) : &tube;
    if (to != site_) { site_ = to; tubeView_ = {}; tubeSeen_ = 0; tubePlace_ = tubeHere_ = other ? int(Twitch::LiveNow) : int(YouTube::Home); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; tubeWay_.clear(); to->open(dataFolder + (other ? "/twitch" : "/youtube")); to->go(tubePlace_); }
    else to->open(dataFolder + (other ? "/twitch" : "/youtube"));
    tubeMenu_ = true; tubeCard_ = false; go(Page::Tube);
}

const TubeItem *App::tubeItem() const {
    const auto &rows = tubeView_.rows; if (rows.empty()) return nullptr;
    const size_t row = grid(tubeView_) ? 0 : size_t(tubeLine_), at = grid(tubeView_) ? size_t(tubeLine_ * kWide + tubeCol_) : size_t(tubeCol_); return row < rows.size() && at < rows[row].items.size() ? &rows[row].items[at] : nullptr;
}

std::vector<std::string> App::tubeOptions() const {
    const auto on = [&](bool x) { return std::string(t(x ? tr::on : tr::off)); }; const auto pick = [&](const Text &name, const std::string &v) { return std::string(t(name)) + ":  ‹ " + v + " ›"; };
    if (onTwitch()) return { pick(tr::tubeQuality, lines(set.tubeHeight)), pick(tr::twitchChat, on(set.twitchChat)), pick(tr::twitchOwn, on(set.twitchOwn)) };
    return { pick(tr::tubeQuality, lines(set.tubeHeight)), pick(tr::tubeSkipSet, set.tubeSkip > 1 ? on(true) + " " + t(tr::tubeSkipAll) : on(set.tubeSkip > 0)), pick(tr::tubeTitles, on(set.tubeTitles)), pick(tr::tubeShorts, on(set.tubeShorts)), pick(tr::tubeUnseen, on(set.tubeUnseen)) };
}

void App::tubePress(uint32_t b, int dx, int dy) {
    const Site::View &v = tubeView_;
    if (tubeCard_) {                                   // what else there is to do with the one that is picked
        const TubeItem *i = tubeItem(); const bool channel = i && (i->kind == TubeItem::Video) && !i->channelId.empty(); if (b == PAD_CIRCLE || b == PAD_OPTIONS || !i) { tubeCard_ = false; return; }
        tubeRow_ = std::clamp(tubeRow_ + dy, 0, channel ? 1 : 0); if (b != PAD_CROSS) return;
        tubeCard_ = false; if (tubeRow_ == 0) { site_->line(*i); return; }
        TubeItem c; c.kind = TubeItem::Channel; c.id = i->channelId; c.title = i->channel; tubeWay_.push_back({ tubeLine_, tubeCol_ }); tubeLine_ = tubeCol_ = 0; site_->enter(c); return;
    }
    if (!v.code.empty()) { if (b == PAD_CIRCLE) { if (onTwitch()) twitch.go(tubeHere_ = Twitch::Followed); else tube.go(YouTube::Home); } return; }
    if (tubeMenu_) {
        if (b == PAD_CIRCLE) { go(Page::Stream); return; }
        if (dy) { tubePlace_ = (tubePlace_ + dy + sitePlaces()) % sitePlaces(); return; }
        const bool options = tubePlace_ == siteOptions(); if (b != PAD_CROSS && dx <= 0) return;
        if (tubePlace_ == YouTube::Search) { if (b == PAD_CROSS) type(Typing::Search, ""); else if (tubeItem()) tubeMenu_ = false; return; }
        if (onTwitch() && tubePlace_ == Twitch::Account) { if (b == PAD_CROSS) { tubeHere_ = Twitch::Followed; tubeWay_.clear(); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; if (v.signedIn) twitch.signOut(); else twitch.signIn(); } return; }
        if (!onTwitch() && tubePlace_ == YouTube::Account) { if (b == PAD_CROSS) { if (v.signedIn) tube.signOut(); else tube.signIn(); } return; }
        if (b == PAD_CROSS || (tubeHere_ != tubePlace_ && !options)) { if (tubeHere_ != tubePlace_ || b == PAD_CROSS) { tubeHere_ = tubePlace_; tubeWay_.clear(); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; if (!options) site_->go(tubePlace_); } }
        if (options) { tubeHere_ = tubePlace_; tubeRow_ = 0; tubeMenu_ = false; } else tubeMenu_ = b == PAD_CROSS ? tubePlace_ == YouTube::Search : false;
        return;
    }
    if (tubeHere_ == siteOptions()) {
        if (b == PAD_CIRCLE) { tubeMenu_ = true; return; }
        tubeRow_ = std::clamp(tubeRow_ + dy, 0, int(tubeOptions().size()) - 1); const int by = dx ? dx : b == PAD_CROSS ? 1 : 0; if (!by) return;
        if (tubeRow_ == 0) set.tubeHeight = step(set.tubeHeight, by); else if (onTwitch()) { bool &x = tubeRow_ == 1 ? set.twitchChat : set.twitchOwn; x = !x; } else if (tubeRow_ == 1) set.tubeSkip = (set.tubeSkip + by + 3) % 3; else { bool &x = tubeRow_ == 2 ? set.tubeTitles : tubeRow_ == 3 ? set.tubeShorts : set.tubeUnseen; x = !x; }
        save(); tubeWishes(); return;
    }
    if (b == PAD_CIRCLE) { if (site_->back()) { if (!tubeWay_.empty()) { tubeLine_ = tubeWay_.back().first; tubeCol_ = tubeWay_.back().second; tubeWay_.pop_back(); } } else tubeMenu_ = true; return; }
    if (b == PAD_SQUARE) { site_->again(); return; }
    if (dx < 0 && tubeCol_ == 0) { tubeMenu_ = true; return; }
    const int n = linesOf(v); if (!n) { if (b == PAD_CROSS) site_->again(); return; }
    if (dy) { const int to = std::clamp(tubeLine_ + dy, 0, n - 1); if (to != tubeLine_) { if (!grid(v)) { if (tubeCols_.size() < v.rows.size()) tubeCols_.resize(v.rows.size()); tubeCols_[size_t(tubeLine_)] = tubeCol_; tubeCol_ = tubeCols_[size_t(to)]; } tubeLine_ = to; } }
    const int row = grid(v) ? 0 : tubeLine_, many = grid(v) ? std::min(kWide, int(v.rows[0].items.size()) - tubeLine_ * kWide) : int(v.rows[size_t(row)].items.size()); tubeCol_ = std::clamp(tubeCol_ + dx, 0, std::max(0, many - 1));
    if (!grid(v) && tubeCol_ > many - 6) site_->more(row);
    if (tubeLine_ > n - 4) { if (grid(v) && !v.rows[0].more.empty()) site_->more(0); else site_->more(-1); }
    const TubeItem *i = tubeItem(); if (!i) return;
    if (b == PAD_OPTIONS && (i->kind == TubeItem::Video || (onTwitch() && i->kind == TubeItem::Channel))) { tubeCard_ = true; tubeRow_ = 0; }
    if (b != PAD_CROSS) return;
    if (i->kind == TubeItem::Video) { startTube(*i, -1); return; }
    const TubeItem open = *i; tubeWay_.push_back({ tubeLine_, tubeCol_ }); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; site_->enter(open);
}

void App::tubeUpdate(float dt) {
    const int before = tubeView_.number; if (site_->view(tubeView_, tubeSeen_) && before != tubeView_.number) tubeCols_.assign(tubeView_.rows.size(), 0);
    const int n = linesOf(tubeView_); tubeLine_ = std::clamp(tubeLine_, 0, std::max(0, n - 1)); if (!tubeItem() && n) tubeCol_ = 0;
    const float target = float(std::max(0, std::min(tubeLine_, n - 2))); tubeScroll_ += (target - tubeScroll_) * (1.f - std::exp(-dt * 14.f)); if (std::fabs(target - tubeScroll_) < .002f) tubeScroll_ = target;
    const float side = float(std::max(0, tubeCol_ - (kWide - 1))); tubeSide_ += (side - tubeSide_) * (1.f - std::exp(-dt * 14.f)); if (std::fabs(side - tubeSide_) < .002f) tubeSide_ = side;
    for (int l = std::min(n, int(tubeScroll_) + 4) - 1; l >= std::max(0, int(tubeScroll_) - 1); --l) {
        const bool g = grid(tubeView_); const auto &items = tubeView_.rows[g ? 0 : size_t(l)].items; const int col = g ? 0 : l == tubeLine_ ? tubeCol_ : size_t(l) < tubeCols_.size() ? tubeCols_[size_t(l)] : 0, from = g ? l * kWide : std::max(0, col - kWide);
        for (int i = std::min(int(items.size()), from + (g ? kWide : 2 * kWide + 1)) - 1; i >= from; --i) if (items[size_t(i)].pictureFile.empty()) site_->want(items[size_t(i)]); else if (coversWanted.size() < 40) coversWanted.push_back("file:" + items[size_t(i)].pictureFile);
    }
}

void App::drawTube() {
    const Theme &c = th(); const Site::View &v = tubeView_; backdrop(.7f); top(); const float r = 14 * c.round;
    // the menu
    const float mh = float(sitePlaces()) * 60 + 28; ui.fill(48, kTop - 14, 300, mh, c.surfaceDeep.alpha(.86f), 20 * c.round); ui.line(48, kTop - 14, 300, mh, c.border, 20 * c.round, 1.3f);
    for (int i = 0; i < sitePlaces(); ++i) {
        const Row &row = onTwitch() ? kTwitch[i] : kMenu[i];
        const float y = kTop + float(i) * 60; const bool on = tubeMenu_ && i == tubePlace_, here = i == tubeHere_; if (on) { ui.fill(60, y + 3, 276, 54, c.accent.alpha(.24f), r); ui.line(60, y + 3, 276, 54, c.accent, r, 2.4f); } else if (here) ui.fill(60, y + 3, 276, 54, c.accent.alpha(.10f), r);
        ui.icon(row.icon, 78, y + 16, 28, on || here ? c.accent2 : c.label); ui.fit(t(i == (onTwitch() ? int(Twitch::Account) : int(YouTube::Account)) && v.signedIn ? tr::tubeOut : *row.name), 122, y + 17, 205, { on || here ? c.strong : c.body, 21, on ? c.heading : c.text });
    }
    if (!v.title.empty()) ui.text(cut(v.title, { c.head, 32 * c.headScale, c.heading }, 1100), kLeft, 112, { c.head, 32 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    if (typing()) { drawKeys(); return; }
    const float mid = kLeft + (W - kLeft) / 2 - 20;
    if (!v.code.empty()) {
        const float w = 1160, h = 430, x = mid - w / 2, y = 300; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.97f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f);
        drawCode(mid, y + 50, w - 100, tr::tubeHow, v.address, v.code, v.link.empty() ? "https://" + v.address : v.link); hints({ { "○", t(tr::back) } }, H - 58); return;
    }
    if (tubeHere_ == siteOptions()) {
        const std::vector<std::string> o = tubeOptions(); const float w = 1060, h = float(o.size()) * 78 + 60, x = mid - w / 2, y = 230; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.95f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.4f), 22 * c.round, 1.6f);
        for (int i = 0; i < int(o.size()); ++i) primary(x + 40, y + 32 + float(i) * 78, w - 80, 60, o[size_t(i)], !tubeMenu_ && i == tubeRow_);
        hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 58); return;
    }
    if (v.rows.empty()) { ui.wrap(t(v.busy ? tr::mediaWait : v.message ? *v.message : tr::mediaEmpty), mid, H / 2 - 50, 1100, { c.strong, 30, v.message ? c.accent2 : c.heading, c.bg.alpha(.8f), 3 }, Align::Center, 3); hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 58); return; }
    const bool g = grid(v); const int n = linesOf(v);
    for (int l = std::max(0, int(tubeScroll_) - 1); l < std::min(n, int(tubeScroll_) + 4); ++l) {
        const float y = kTop + (float(l) - tubeScroll_) * kLine, a = std::clamp(std::min((y - 40) / 110, (H - 140 - y) / 130), 0.f, 1.f); if (a <= 0) continue;
        const TubeRow &row = v.rows[g ? 0 : size_t(l)]; const bool mine = l == tubeLine_ && !tubeMenu_; const float cy = g ? y : y + 38, side = g ? 0 : l == tubeLine_ ? tubeSide_ : float(std::max(0, (size_t(l) < tubeCols_.size() ? tubeCols_[size_t(l)] : 0) - (kWide - 1)));
        if (!g) ui.text(cut(row.name ? t(*row.name) : row.title, { c.strong, 23, c.text }, 1300), kLeft, y, { c.strong, 23, (l == tubeLine_ ? c.heading : c.text).alpha(a), c.bg.alpha(.8f * a), 3 });
        for (int i = g ? l * kWide : std::max(0, int(side) - 1), end = std::min(int(row.items.size()), g ? i + kWide : int(side) + kWide + 2); i < end; ++i) {
            const float x = kLeft + (float(g ? i % kWide : i) - side) * (kCardW + kGap), k = a * std::clamp((x - kLeft + 90) / 90, 0.f, 1.f); if (k <= 0 || x > W) continue;
            const TubeItem &m = row.items[size_t(i)]; const bool on = mine && (g ? i % kWide : i) == tubeCol_; const float grow = on ? 7 : 0, px = x - grow, py = cy - grow, pw = kCardW + 2 * grow, ph = kCardH + 2 * grow; MediaItem p; p.pictureFile = m.pictureFile;
            if (on) ui.glow(px, py, pw, ph, c.accent.alpha((.65f + .1f * std::sin(glowTime_ * 3.f)) * k), r, 22, 5);
            ui.fill(px, py, pw, ph, c.surfaceDeep.alpha(.95f * k), r); const float up = ph * .75f; if (!(m.upright ? poster(p, px + (pw - up) / 2, py, up, ph, 0, k) : poster(p, px, py, pw, ph, r, k))) ui.icon(m.kind == TubeItem::Channel ? icon::globe : m.kind == TubeItem::List ? icon::folder : icon::play, x + kCardW / 2 - 28, cy + kCardH / 2 - 28, 56, c.dim.alpha(k));
            const std::string badge = m.live ? "LIVE" : m.kind == TubeItem::List && !m.upright ? t(tr::tubeLists) : m.badge; if (!badge.empty()) { const float bw = ui.width(badge, { c.strong, 16 }) + 18; ui.fill(px + pw - bw - 10, py + ph - 36, bw, 26, m.live ? rgb(0xd81e2c, .95f * k) : rgb(0, .8f * k), 6 * c.round); ui.text(badge, px + pw - bw / 2 - 10, py + ph - 33, { c.strong, 16, rgb(0xffffff, k) }, Align::Center); }
            if (m.seen > 1) { ui.fill(px, py + ph - 5, pw, 5, rgb(0xffffff, .3f * k)); ui.fill(px, py + ph - 5, pw * float(m.seen) / 100, 5, c.accent.alpha(k)); }
            ui.line(px, py, pw, ph, on ? c.accent.alpha(k) : c.border.alpha(k), r, on ? 3.5f : 1.3f);
            const Ui::Style s{ on ? c.strong : c.body, 18, (on ? c.heading : c.text).alpha(k), c.bg.alpha(.75f * k), 2 }, s2{ c.body, 15, c.label.alpha(k), c.bg.alpha(.75f * k), 2 }; const float th1 = ui.wrap(m.title, x, cy + kCardH + 12, kCardW, s, Align::Left, 2); std::string under = m.kind == TubeItem::Channel && onTwitch() ? "" : m.channel; if (!m.detail.empty()) under += (under.empty() ? "" : " · ") + m.detail; ui.text(cut(under, s2, kCardW), x, cy + kCardH + 14 + th1, s2);
        }
    }
    ui.shape(FillDown, 0, H - 120, W, 120, c.bg.alpha(0), c.bg.alpha(.96f)); const TubeItem *i = tubeItem();
    if (tubeCard_ && i) { const bool in = site_->inLine(*i); std::vector<std::string> o{ t(onTwitch() ? in ? tr::twitchLeave : tr::twitchFollow : in ? tr::tubeRemove : tr::tubeAdd) }; if (i->kind == TubeItem::Video && !i->channelId.empty()) o.push_back(t(tr::tubeChannel)); card(i->channel.empty() ? onTwitch() ? "Twitch" : "YouTube" : i->channel, i->title, o, tubeRow_); hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 58); return; }
    if (tubeMenu_) hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 58); else hints({ { "×", t(i && i->kind == TubeItem::Video ? tr::mediaPlay : tr::open) }, { "≡", t(tr::tubeMenu) }, { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58);
}

// ---- while a video plays

void App::startTube(const TubeItem &item, double from) {
    player.close(); tubeFilm_ = true; tubeOpened_ = filmTold_ = false; tubeOver_ = false; tubeSaid_ = 0; tubeLive_ = onTwitch() && item.live; said_.clear(); spared_ = 0; osd_ = 4; seekWanted_ = -1; skipTo_ = 0; tubeSkipped_.clear(); if (from < 0) { tubeSpeed_ = 1; tubeTries_ = 0; }
    film_ = {}; film_.title = item.title; film_.sub = item.channel; site_->play(item, from); filmStarted = true; if (page != Page::Film) go(Page::Film);
}
void App::leaveTube() { site_->stop(); player.close(); tubeFilm_ = tubeOver_ = tubeLive_ = false; go(Page::Tube); if (onTwitch() ? tubeHere_ == Twitch::Followed : tubeHere_ == YouTube::History || tubeHere_ == YouTube::Queue) site_->again(); }

enum { TubeSpeed, TubeQuality, TubeSmooth, TubeHigh, TubeLike, TubeSubscribe, TubeChannel, TubeChat, TubeFollow };
std::vector<int> App::tubeRows() const {
    if (tubeLive_) return { TubeChat, TubeQuality, TubeSmooth, TubeFollow, TubeChannel };
    if (onTwitch()) return { TubeSpeed, TubeQuality, TubeSmooth, TubeFollow, TubeChannel };
    std::vector<int> out{ TubeSpeed, TubeQuality, TubeSmooth }; if (tubeHigh_ > 0) out.push_back(TubeHigh);
    if (tubeView_.signedIn) { out.push_back(TubeLike); out.push_back(TubeSubscribe); }
    out.push_back(TubeChannel); return out;
}
bool App::tubeFilmPress(uint32_t b, int dx, int dy) {    // true: it was for this
    if (site_->state() == Site::State::Failed || player.state() == Player::State::Failed) { if (b == PAD_CROSS || b == PAD_CIRCLE) leaveTube(); return true; }
    if (tubeOver_) {
        const std::vector<int> rows = tubeRows(); osd_ = 4; if (b == PAD_CIRCLE || b == PAD_OPTIONS) { tubeOver_ = false; return true; }
        tubeRow_ = std::clamp(tubeRow_ + dy, 0, int(rows.size()) - 1); const int row = rows[size_t(tubeRow_)], by = dx ? dx : b == PAD_CROSS ? 1 : 0; if (!by) return true;
        const TubeItem now = site_->now();
        if (row == TubeSpeed) { tubeSpeed_ = std::clamp(tubeSpeed_ + .25 * by, .25, 2.); if (b == PAD_CROSS && tubeSpeed_ >= 2) tubeSpeed_ = 1; player.setSpeed(tubeSpeed_); }
        else if (row == TubeQuality) { set.tubeHeight = step(set.tubeHeight, by); save(); tubeWishes(); tubeOver_ = true; tubeAgain_ = .8f; }
        else if (row == TubeSmooth) { set.smooth = !set.smooth; save(); }
        else if (row == TubeChat) { set.twitchChat = !set.twitchChat; save(); tubeWishes(); if (set.twitchChat) tubeAgain_ = .8f; }
        else if (b != PAD_CROSS) return true;
        else if (row == TubeHigh) { player.seek(tubeHigh_); tubeOver_ = false; }
        else if (row == TubeFollow) site_->line(now);
        else if (row == TubeLike) tube.like(tube.liked() == 1 ? 0 : 1);
        else if (row == TubeSubscribe) tube.subscribe(!tube.subscribed());
        else if (row == TubeChannel && !now.channelId.empty()) { TubeItem c; c.kind = TubeItem::Channel; c.id = now.channelId; c.title = now.channel; leaveTube(); tubeMenu_ = false; tubeWay_.push_back({ tubeLine_, tubeCol_ }); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; site_->enter(c); }
        return true;
    }
    if (b == PAD_OPTIONS) { tubeOver_ = true; tubeRow_ = 0; osd_ = 4; return true; }
    if (b == PAD_CIRCLE) { leaveTube(); return true; }
    if (b == PAD_SQUARE) { if (TubeItem n; site_->next(n)) startTube(n, -1); return true; }
    if ((dx || b == PAD_L1 || b == PAD_R1) && player.duration() <= 0) { osd_ = 4; return true; }       // (a broadcast)
    return false;
}

void App::tubeFilmUpdate(float dt) {
    const Site::State s = site_->state(); site_->view(tubeView_, tubeSeen_); tubeSaid_ -= dt; if (tubeLive_) { twitch.chat(said_, saidSeen_); if (const int n = twitch.spared(); n != spared_) { spared_ = n; tubeSaid_ = 3; } }
    if (tubeAgain_ > 0 && (tubeAgain_ -= dt) <= 0) { const bool over = tubeOver_; startTube(site_->now(), std::max(0., player.position())); tubeOver_ = over; return; }      // (with another quality)
    if (s == Site::State::Ready && !tubeOpened_) { tubeOpened_ = true; const TubeItem n = site_->now(); film_.title = n.title; film_.sub = n.channel; player.open(site_->reel()); player.setSpeed(tubeSpeed_); }
    if (!tubeOpened_) return;
    const Player::State p = player.state(); const double at = player.position(), all = player.duration();
    if (p == Player::State::Playing && at > 60 && !player.waiting()) tubeTries_ = 0;
    if (p == Player::State::Ended && tubeLive_ && !filmTold_) { player.close(); if (site_->goesOn()) { player.open(site_->reel()); osd_ = std::min(osd_, 0.f); return; } leaveTube(); return; }      // (what comes now has another size, or there was a gap)
    if (p == Player::State::Failed && tubeTries_ < 5) { ++tubeTries_; if (player.refused()) site_->refused(); startTube(site_->now(), std::max(0., at)); return; }      // (an address only holds for some hours: ask anew)
    for (const auto &x : site_->takeSubtitles()) player.addSubtitle(x.first, x.second);
    if (seekWanted_ >= 0 && (seekSoon_ -= dt) <= 0) { player.seek(seekWanted_); seekWanted_ = -1; }
    if (p == Player::State::Playing && !player.waiting()) site_->progress(at, all);
    skipTo_ = 0; tubeHigh_ = 0;
    for (const TubeSkip &k : site_->skips()) {
        if (k.kind == "poi_highlight") { if (at < k.from) tubeHigh_ = k.from; continue; }
        if (at < k.from || at >= k.to - .4 || player.waiting()) continue;
        if (!k.byItself || tubeSkipped_.count(k.from)) skipTo_ = k.to;                             // (who goes back into it wants to see it)
        else if (seekWanted_ < 0) { tubeSkipped_.insert(k.from); tubeSaid_ = 3; player.seek(all > 0 && k.to > all - 1 ? all : k.to); break; }
    }
    TubeItem n; nextOffered_ = all > 60 && at > all - 12 && site_->next(n);
    if (skipTo_ > 0 || nextOffered_ || player.paused() || player.waiting() || tubeOver_) osd_ = std::max(osd_, .2f);
    if (p == Player::State::Ended && !filmTold_) { filmTold_ = true; site_->progress(all, all, true); if (site_->next(n)) startTube(n, -1); else leaveTube(); }
}

void App::drawTubeFilm() {                             // over the film's own page
    const Theme &c = th(); std::string more; const Text *why = site_->state() == Site::State::Failed ? site_->why(more) : nullptr;
    if (why) {
        backdrop(.62f); top(); const float w = 1100, h = 350, x = (W - w) / 2, y = (H - h) / 2; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
        ui.icon(icon::tv, W / 2 - 40, y + 36, 80, c.accent2); ui.fit(t(*why), W / 2, y + 136, w - 80, { c.strong, 30, c.heading }, Align::Center); ui.wrap(more, W / 2, y + 196, w - 120, { c.body, 22, c.label }, Align::Center, 4); hints({ { "×", t(tr::back) } }, H - 62); return;
    }
    if (player.state() == Player::State::Failed) return;
    if (chatWidth() > 0) drawChat();
    if (tubeSaid_ > 0) { const float a = std::min(1.f, tubeSaid_ * 2); const Ui::Style s{ c.strong, 22, rgb(0xffffff, a) }; const std::string words = onTwitch() ? t(tr::twitchSpared) : std::string("SponsorBlock:  ") + t(tr::tubeSkipped); const float w = ui.width(words, s) + 56; const float right = W - chatWidth(); ui.fill(right - w - 60, 180, w, 52, rgb(0x08070c, .82f * a), 26 * c.round); ui.text(words, right - w / 2 - 60, 192, s, Align::Center); }
    if (!tubeOver_) return;
    const std::vector<int> rows = tubeRows(); char speed[16]; std::snprintf(speed, sizeof(speed), "%g×", tubeSpeed_); std::vector<std::string> o; const auto pick = [&](const Text &name, const std::string &v) { return std::string(t(name)) + ":  ‹ " + v + " ›"; };
    for (const int k : rows) o.push_back(k == TubeSpeed ? pick(tr::tubeSpeed, speed) : k == TubeQuality ? pick(tr::tubeQuality, lines(set.tubeHeight)) : k == TubeSmooth ? pick(tr::smooth, t(set.smooth ? tr::on : tr::off)) : k == TubeHigh ? t(tr::tubeHigh) : k == TubeChat ? pick(tr::twitchChat, t(set.twitchChat ? tr::on : tr::off)) : k == TubeFollow ? t(site_->inLine(site_->now()) ? tr::twitchLeave : tr::twitchFollow) : k == TubeLike ? std::string(t(tr::tubeLike)) + (tube.liked() == 1 ? "  ✓" : "") : k == TubeSubscribe ? std::string(t(tr::tubeSubscribe)) + (tube.subscribed() ? "  ✓" : "") : t(tr::tubeChannel));
    card(film_.sub.empty() ? onTwitch() ? "Twitch" : "YouTube" : film_.sub, film_.title, o, tubeRow_); hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 62);
}

void App::drawChat() {                                 // beside the picture, the newest line at the bottom
    const Theme &c = th(); const float w = chatWidth(), x = W - w, in = w - 40; ui.fill(x, 0, w, H, c.surfaceDeep); ui.fill(x, 0, 2, H, c.border); ui.text(t(tr::twitchChat), x + 20, 26, { c.strong, 22, c.heading }); float y = H - 24;
    for (size_t i = said_.size(); i-- > 0 && y > 90;) {
        const Said &s = said_[i]; const Ui::Style words{ c.body, 19, c.text }, who{ c.strong, 18, rgb(s.color) }; const float h = ui.wrap(s.text, 0, 0, in, words, Align::Left, 6, true) + 24; y -= h + 12; if (y < 70) break;
        ui.text(cut(s.name, who, in), x + 20, y, who); ui.wrap(s.text, x + 20, y + 24, in, words, Align::Left, 6);
    }
}

}  // namespace vey
