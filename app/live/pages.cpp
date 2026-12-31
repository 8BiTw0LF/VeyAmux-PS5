// The pages of Moonlight: the PCs at home, their games, and the game itself while it is played.
#include <algorithm>
#include <cmath>

#include "../../ps5/src/platform.h"
#include "../app.h"
#include "../ui_icons.h"

namespace vey {

namespace {
constexpr float W = 1920, H = 1080;
constexpr int kHeights[] = { 720, 1080, 1440, 2160 }, kRates[] = { 30, 60, 120 }, kSpeeds[] = { 0, 10, 20, 30, 50, 80, 100, 150 };
template <size_t N> int next(const int (&all)[N], int now, int step) { const int n = int(N), i = int(std::find(all, all + n, now) - all); return all[(i % n + step + n) % n]; }
enum { LiveResume, LiveSmooth, LiveNumbers, LiveLeave, LiveQuit, LiveRows };
}  // namespace

void App::openMoon() { typing_ = Typing::Nothing; moonPicked_ = 0; moonScroll_ = 0; moonCard_ = false; moon.live = &live; moon.open(dataFolder + "/moonlight"); moonView_ = moon.view(); go(Page::Moon); }

std::vector<std::string> App::moonChoices() const {
    const auto pick = [&](const Text &name, const std::string &value) { return std::string(t(name)) + ":  ‹ " + value + " ›"; };
    std::vector<std::string> out{ pick(tr::liveSize, set.liveHeight == 2160 ? "4K" : std::to_string(set.liveHeight) + "p"), pick(tr::liveRate, std::to_string(set.liveRate)), pick(tr::liveSpeed, set.liveSpeed ? std::to_string(set.liveSpeed) + " Mbit/s" : t(tr::liveAuto)) };
    if (!moonView_.inPc && size_t(moonPicked_) < moonView_.items.size() && moonView_.items[size_t(moonPicked_)].kind == Moonlight::Item::Pc) out.push_back(std::string(t(tr::moonForget)) + " " + moonView_.items[size_t(moonPicked_)].name);
    return out;
}

void App::moonPress(uint32_t b, int dx, int dy) {
    const Moonlight::View &v = moonView_; const int n = int(v.items.size());
    if (moonCard_) {
        const int rows = int(moonChoices().size()); moonRow_ = std::clamp(moonRow_ + dy, 0, rows - 1); if (b == PAD_CIRCLE || b == PAD_OPTIONS) { moonCard_ = false; return; }
        if (moonRow_ == 3) { if (b == PAD_CROSS) { moon.forget(moonPicked_); moonCard_ = false; } return; }
        if (const int step = dx ? dx : b == PAD_CROSS ? 1 : 0) { int &x = moonRow_ == 0 ? set.liveHeight : moonRow_ == 1 ? set.liveRate : set.liveSpeed; x = moonRow_ == 0 ? next(kHeights, x, step) : moonRow_ == 1 ? next(kRates, x, step) : next(kSpeeds, x, step); save(); }
        return;
    }
    if (b == PAD_CIRCLE) { if (moon.back()) moonPicked_ = moonAt_; else go(Page::Remote); moonScroll_ = 0; return; }
    if (!v.pin.empty()) return;
    if (b == PAD_OPTIONS) { moonCard_ = true; moonRow_ = 0; return; }
    if (b == PAD_SQUARE || (b == PAD_CROSS && !n)) { if (n && !v.running.empty()) moon.quitGame(); else moon.refresh(); return; }
    if (!n) return;
    const int c = v.inPc ? 7 : 5; if (dx) moonPicked_ = std::clamp(moonPicked_ + dx, 0, n - 1);
    if (dy > 0 && moonPicked_ / c < (n - 1) / c) moonPicked_ = std::min(moonPicked_ + c, n - 1);
    if (dy < 0 && moonPicked_ >= c) moonPicked_ -= c;
    if (b != PAD_CROSS) return;
    const Moonlight::Item &i = v.items[size_t(moonPicked_)];
    if (i.kind == Moonlight::Item::Add) type(Typing::Pc, "");
    else if (i.kind != Moonlight::Item::Game) { moonAt_ = moonPicked_; moon.enter(moonPicked_); moonPicked_ = 0; }
    else if (moon.play(moonPicked_, { set.liveHeight, set.liveRate, set.liveSpeed, hdrShown }, set.speakers != 0)) { fromStart_ = false; beginLive({ Played::Pc, std::to_string(i.game), moon.openPc(), i.name, i.pictureFile, 0 }); }
}
void App::beginLive(const Played &p) { Played now = p; now.when = 0; recent.add(now); liveName_ = p.name; menu_ = false; menuRow_ = 0; touch_ = liveClick_ = 0; touchUsed_ = false; tip_ = 7; waitRelease_ = true; filmStarted = true; go(Page::Live); }

void App::moonUpdate(float dt) {
    moonView_ = moon.view(); const int n = int(moonView_.items.size()), c = moonView_.inPc ? 7 : 5; moonPicked_ = std::clamp(moonPicked_, 0, std::max(0, n - 1)); if (!moonView_.inPc) return;
    const float target = float(std::max(0, std::min(moonPicked_ / c, (n - 1) / c - 1))); moonScroll_ += (target - moonScroll_) * (1.f - std::exp(-dt * 14.f)); if (std::fabs(target - moonScroll_) < .002f) moonScroll_ = target;
    const int from = std::max(0, int(moonScroll_)) * c; for (int i = std::min(n, from + 3 * c) - 1; i >= from; --i) if (const std::string &f = moonView_.items[size_t(i)].pictureFile; !f.empty()) coversWanted.push_back("file:" + f); else moon.want(i);
}

void App::drawMoon() {
    const Theme &c = th(); const Moonlight::View &v = moonView_; backdrop(.68f); top(); if (typing()) { drawKeys(); return; }
    ui.text(cut(v.inPc ? "Moonlight  ›  " + v.pc : std::string("Moonlight"), { c.head, 36 * c.headScale, c.heading }, W - 192), 96, 112, { c.head, 36 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    const int n = int(v.items.size()), columns = v.inPc ? 7 : 5; const float w = v.inPc ? 200 : 316, h = v.inPc ? 267 : 250, gap = v.inPc ? 34 : 28, rowH = v.inPc ? 344 : 278, r = (v.inPc ? 14 : 20) * c.round; const int wide = std::min(n, columns);
    const float left = (W - float(wide) * w - float(wide - 1) * gap) / 2, first = v.inPc ? 196 : 380;
    if (!v.inPc) ui.wrap(t(tr::moonHow), W / 2, 210, 1300, { c.body, 25, c.text, c.bg.alpha(.8f), 2 }, Align::Center, 3);
    for (int i = 0; i < n; ++i) {
        const Moonlight::Item &m = v.items[size_t(i)]; const float x = left + float(i % columns) * (w + gap), y = first + (float(i / columns) - moonScroll_) * rowH, a = std::clamp(std::min((y + 40) / 160, (960 - y) / 110), 0.f, 1.f); if (a <= 0 || y < -h) continue;
        const bool on = i == moonPicked_; const float grow = on ? 8 : 0, px = x - grow, py = y - grow, pw = w + 2 * grow, ph = h + 2 * grow;
        if (on) ui.glow(px, py, pw, ph, c.accent.alpha((.65f + .1f * std::sin(glowTime_ * 3.f)) * a), r, 22, 5);
        ui.fill(px, py, pw, ph, c.surfaceDeep.alpha(.95f * a), r);
        if (v.inPc) {
            MediaItem picture; picture.pictureFile = m.pictureFile; if (!poster(picture, px, py, pw, ph, r, a)) { ui.icon(icon::gamepad, x + w / 2 - 34, y + 60, 68, (on ? c.accent2 : c.dim).alpha(a)); ui.wrap(m.name, x + w / 2, y + 150, w - 24, { c.strong, 20, c.text.alpha(a) }, Align::Center, 3); }
            if (m.running) { ui.fill(px, py + ph - 38, pw, 38, c.accent.alpha(.95f * a), r); ui.fit(t(tr::moonRunning), px + pw / 2, py + ph - 32, pw - 16, { c.strong, 19, c.accentInk.alpha(a) }, Align::Center); }
            const Ui::Style s{ on ? c.strong : c.body, 19, (on ? c.heading : c.text).alpha(a), c.bg.alpha(.7f * a), 2 }; ui.text(cut(m.name, s, w), x + w / 2, y + h + 14, s, Align::Center);
        } else {
            const bool add = m.kind == Moonlight::Item::Add; ui.icon(add ? icon::search : icon::display, x + w / 2 - 46, y + 34, 92, (on ? c.accent2 : m.online || add ? c.label : c.dim).alpha(a));
            ui.fit(add ? t(tr::moonAdd) : m.name, x + w / 2, y + 150, w - 32, { c.strong, 25, c.heading.alpha(a) }, Align::Center); if (!add) ui.fit(t(!m.online ? tr::moonOffline : m.paired ? tr::moonOnline : tr::moonNew), x + w / 2, y + 192, w - 32, { c.body, 19, (m.online ? c.accent2 : c.dim).alpha(a) }, Align::Center);
        }
        ui.line(px, py, pw, ph, on ? c.accent.alpha(a) : c.border.alpha(a), r, on ? 3.5f : 1.3f);
    }
    const Text *line = v.message ? v.message : v.busy && (!v.inPc || !n) ? v.inPc ? &tr::mediaWait : &tr::moonLooking : nullptr;
    if (line && v.pin.empty()) ui.wrap(t(*line), W / 2, n && v.inPc ? H - 150 : v.inPc ? H / 2 - 30 : 720, 1300, { c.strong, 28, v.message ? c.accent2 : c.text, c.bg.alpha(.85f), 3 }, Align::Center, 3);
    if (!v.pin.empty()) {
        const float cw = 1060, ch = 420, x = (W - cw) / 2, y = (H - ch) / 2 - 10; ui.fill(0, 0, W, H, rgb(0, .45f)); ui.fill(x, y, cw, ch, c.surfaceDeep.alpha(.98f), 22 * c.round); ui.line(x, y, cw, ch, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f);
        ui.fit(v.pc, W / 2, y + 36, cw - 80, { c.head, 40 * c.headScale, c.heading, {}, 0, c.headCaps }, Align::Center); ui.wrap(t(tr::moonPin), W / 2, y + 112, cw - 140, { c.body, 25, c.text }, Align::Center, 3);
        std::string spaced; for (const char d : v.pin) spaced += (spaced.empty() ? "" : " ") + std::string(1, d); ui.fit(spaced, W / 2, y + 240, cw - 80, { MonoBold, 104, c.heading }, Align::Center); hints({ { "○", t(tr::back) } }, H - 62); return;
    }
    if (moonCard_) { card(t(tr::liveQuality), t(tr::liveTip), moonChoices(), moonRow_); hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 62); return; }
    if (!n) { hints({ { "×", t(tr::again) }, { "○", t(tr::back) } }, H - 62); return; }
    const std::string quit = t(tr::liveQuit); hints({ { "×", t(v.inPc ? tr::play : tr::choose) }, { "□", v.inPc && !v.running.empty() ? quit.c_str() : t(tr::again) }, { "≡", t(tr::liveQuality) }, { "○", t(tr::back) } }, H - 62);
}

// ---- while it is played

void App::leaveLive(bool quit) { moon.leave(); menu_ = false; repeat_ = .3f; go(fromStart_ ? Page::Start : Page::Moon); if (quit) moon.quitGame(); else moon.refresh(); }

// The touch pad is itself when it is pressed briefly and the menu when it is held; held with L3 it is Select, with R3 the Guide button
void App::liveControl(const LivePad *pads, int count, float dt) {
    const uint32_t raw = pads[0].buttons, direction = raw & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN), pressed = raw & ~liveBefore_; liveBefore_ = raw; uint32_t fresh = pressed; LivePad p[4]; const Live::State s = live.state();
    if (direction != repeating_) { repeating_ = direction; repeat_ = .38f; } else if (direction && repeat_ <= 0) { fresh |= direction; repeat_ = .10f; }
    if (s != Live::State::Playing) { if (pressed & (s == Live::State::Ended ? PAD_CROSS | PAD_CIRCLE : PAD_CIRCLE)) leaveLive(false); return; }
    for (int i = 0; i < std::min(count, 4); ++i) p[i] = pads[i];
    if (menu_) {
        for (LivePad &x : p) { const bool here = x.here; x = {}; x.here = here; }
        if (fresh & PAD_UP) menuRow_ = (menuRow_ + LiveRows - 1) % LiveRows;
        if (fresh & PAD_DOWN) menuRow_ = (menuRow_ + 1) % LiveRows;
        const bool ok = pressed & PAD_CROSS, change = ok || (fresh & (PAD_LEFT | PAD_RIGHT));
        if ((pressed & (PAD_CIRCLE | PAD_TOUCH_PAD | PAD_OPTIONS)) || (ok && menuRow_ == LiveResume)) { menu_ = false; waitRelease_ = touchUsed_ = true; }
        else if (change && menuRow_ == LiveSmooth) { set.smooth = !set.smooth; save(); }
        else if (change && menuRow_ == LiveNumbers) { set.liveNumbers = !set.liveNumbers; save(); }
        else if (ok && (menuRow_ == LiveLeave || menuRow_ == LiveQuit)) { moon.pads(p, count); leaveLive(menuRow_ == LiveQuit); return; }
        moon.pads(p, count); return;
    }
    p[0].buttons &= ~uint32_t(PAD_TOUCH_PAD);
    if (raw & PAD_TOUCH_PAD) {
        touch_ += dt; if (raw & (PAD_L3 | PAD_R3)) { touchUsed_ = true; p[0].buttons &= ~uint32_t(PAD_L3 | PAD_R3); p[0].buttons |= raw & PAD_L3 ? kPadSelect : kPadGuide; }
        if (touch_ > .45f && !touchUsed_) { menu_ = true; menuRow_ = 0; touchUsed_ = true; for (LivePad &x : p) { const bool here = x.here; x = {}; x.here = here; } moon.pads(p, count); return; }
    } else { if (touch_ > 0 && !touchUsed_) liveClick_ = .1f; touch_ = 0; touchUsed_ = false; }
    if (waitRelease_) { if (raw) { p[0].buttons = 0; } else waitRelease_ = false; }              // (the press that chose the game is not for the game)
    if (liveClick_ > 0) { liveClick_ -= dt; p[0].buttons |= PAD_TOUCH_PAD; }
    moon.pads(p, count);
}

void App::drawLive() {
    const Theme &c = th(); ui.fill(0, 0, W, H, rgb(0)); const Live::State s = live.state(); const Text *why = live.error();
    if (s == Live::State::Ended) {
        backdrop(.62f); top(); const float w = 1100, h = 330, x = (W - w) / 2, y = (H - h) / 2; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
        ui.icon(icon::svc_moonlight, W / 2 - 40, y + 36, 80, c.accent2); ui.fit(t(why ? tr::cannotPlay : tr::gameEnded), W / 2, y + 136, w - 80, { c.strong, 32, c.heading }, Align::Center); if (why) ui.wrap(t(*why), W / 2, y + 196, w - 120, { c.body, 24, c.text }, Align::Center, 3); hints({ { "×", t(tr::back) } }, H - 62); return;
    }
    if (filmPicture) { float w = H * filmAspect, h = H; if (w > W) { w = W; h = W / filmAspect; } ui.picture(PictureB, (W - w) / 2, (H - h) / 2, w, h, 1); }
    else { ui.icon(icon::svc_moonlight, W / 2 - 50, H / 2 - 130, 100, c.accent2); ui.fit(std::string(t(tr::starting)) + "  " + liveName_, W / 2, H / 2 + 6, 1500, { c.strong, 32, c.heading }, Align::Center); hints({ { "○", t(tr::back) } }, H - 62); return; }
    if (set.liveNumbers) {
        const Live::Info i = live.info(); const int ping = moon.ping(); char line[192]; std::snprintf(line, sizeof(line), "%d × %d %s%s   %d%s fps   %.1f ms + %.1f ms   %s   ▾ %d", i.width, i.height, i.codec.c_str(), i.chip ? "" : " (CPU)", int(i.fps + .5), filmGenerating ? (" → " + std::to_string(int(refresh + .5))).c_str() : "", i.decodeMs, i.waitMs, ping >= 0 ? (std::to_string(ping) + " ms").c_str() : "-", i.lost);
        const Ui::Style st{ Mono, 19, rgb(0xffffff) }; const float w = ui.width(line, st) + 48; ui.fill((W - w) / 2, 18, w, 44, rgb(0x08070c, .72f), 14 * c.round); ui.text(line, W / 2, 29, st, Align::Center);
    }
    if (menu_) {
        const float w = 780, rowH = 74, h = LiveRows * rowH + 116, x = (W - w) / 2, y = (H - h) / 2 - 20; ui.fill(0, 0, W, H, rgb(0, .5f)); ui.fill(x, y, w, h, c.surfaceDeep.alpha(.95f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f); ui.fit(liveName_, W / 2, y + 34, w - 80, { c.strong, 28, c.heading }, Align::Center);
        const struct { uint32_t icon; const Text *name; const Text *value; } rows[LiveRows] = { { icon::play, &tr::resume, nullptr }, { icon::sparkles, &tr::smooth, set.smooth ? &tr::on : &tr::off }, { icon::system, &tr::liveNumbers, set.liveNumbers ? &tr::on : &tr::off }, { icon::back, &tr::liveLeave, nullptr }, { icon::close, &tr::liveQuit, nullptr } };
        for (int i = 0; i < LiveRows; ++i) {
            const float ry = y + 94 + float(i) * rowH; const bool on = i == menuRow_; if (on) { ui.fill(x + 16, ry + 4, w - 32, rowH - 8, c.accent.alpha(.22f), 13 * c.round); ui.line(x + 16, ry + 4, w - 32, rowH - 8, c.accent, 13 * c.round, 2.4f); }
            ui.icon(rows[i].icon, x + 42, ry + 21, 32, on ? c.accent2 : c.label); ui.fit(t(*rows[i].name), x + 96, ry + 21, rows[i].value ? w - 400 : w - 140, { on ? c.strong : c.body, 24, c.text }); if (rows[i].value) ui.fit(t(*rows[i].value), x + w - 160, ry + 21, 250, { c.strong, 23, on ? c.heading : c.label }, Align::Center);
        }
        ui.fill(W / 2 - 400, H - 74, 800, 52, rgb(0x08070c, .8f), 26 * c.round); hints({ { "×", t(tr::choose) }, { "○", t(tr::resume) } }, H - 62);
    } else if (tip_ > 0) { const float a = std::min(1.f, tip_ * 2); const Ui::Style st{ c.strong, 23, c.text.alpha(a) }; const std::string words = cut(t(tr::liveTip), st, 1500); const float w = ui.width(words, st) + 64; ui.fill((W - w) / 2, H - 120, w, 60, rgb(0x08070c, .8f * a), 30 * c.round); ui.text(words, W / 2, H - 105, st, Align::Center); }
}

}  // namespace vey
