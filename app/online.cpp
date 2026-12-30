// What a player types and signs in to: the keyboard on the screen, netplay in a retro game's menu, and the RetroAchievements account.
#include <algorithm>
#include <cmath>
#include <ctime>

#include "../ps5/src/platform.h"
#include "app.h"
#include "media/net.h"
#include "ui_icons.h"

namespace vey {

namespace {
constexpr float W = 1920, H = 1080;
constexpr int kSheets = 3;                             // small letters, capitals, signs
constexpr const char *kKeys[kSheets][4] = { { "1234567890", "abcdefghij", "klmnopqrst", "uvwxyz.-:/" }, { "1234567890", "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ.-_@" }, { "!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~ .-_@:/&" } };
void wipe(std::string &s) { std::fill(s.begin(), s.end(), '\0'); s.clear(); }
}  // namespace

// ---- the keyboard

void App::type(Typing what, const std::string &start) { typing_ = what; wipe(typed_); typed_ = start; keyX_ = keyY_ = sheet_ = 0; }

void App::keysPress(uint32_t b, int dx, int dy) {
    if (dx) keyX_ = (keyX_ + dx + 10) % 10;
    if (dy) keyY_ = (keyY_ + dy + 4) % 4;
    if (b == PAD_L1 || b == PAD_R1) sheet_ = (sheet_ + (b == PAD_L1 ? kSheets - 1 : 1)) % kSheets;
    if (b == PAD_CROSS && typed_.size() < 128) typed_ += kKeys[sheet_][keyY_][keyX_];
    if (b == PAD_TRIANGLE && typed_.size() < 128) typed_ += ' ';
    if (b == PAD_SQUARE && !typed_.empty()) typed_.pop_back();
    if (b == PAD_CIRCLE) { typing_ = Typing::Nothing; wipe(typed_); }
    if (b != PAD_OPTIONS || typed_.empty()) return;
    const Typing what = typing_; typing_ = Typing::Nothing;
    if (what != Typing::RaPassword) while (!typed_.empty() && typed_.back() == ' ') typed_.pop_back();      // (a password can end in one)
    switch (what) {
    case Typing::Server: set.server = typed_; save(); media.signIn(typed_); break;
    case Typing::Pc: moonAt_ = 0; moon.add(typed_); break;
    case Typing::Host: set.host = typed_; save(); retro.join(typed_); netOpen_ = menu_ = false; waitRelease_ = true; break;
    case Typing::RaUser: raUser_ = typed_; type(Typing::RaPassword, ""); return;
    case Typing::RaPassword: ra.signIn(raUser_, typed_); break;
    case Typing::Search: tubeHere_ = YouTube::Search; tubeWay_.clear(); tubeLine_ = tubeCol_ = 0; tubeScroll_ = 0; tubeMenu_ = false; site_->go(YouTube::Search, typed_); break;
    case Typing::Media: places_.clear(); mediaPicked_ = 0; mediaScroll_ = 0; media.find(typed_); break;
    case Typing::Nothing: break;
    }
    wipe(typed_);
}

void App::drawKeys() {
    const Theme &c = th(); const float key = 96, gap = 12, w = 10 * key + 9 * gap + 96, h = 640, x = (W - w) / 2, y = (H - h) / 2 - 10, r = 22 * c.round; ui.fill(0, 0, W, H, rgb(0, .45f)); ui.fill(x, y, w, h, c.surfaceDeep.alpha(.97f), r); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), r, 1.8f);
    const Text &what = typing_ == Typing::Server ? tr::mediaTypeHow : typing_ == Typing::Host ? tr::netAddress : typing_ == Typing::Pc ? tr::moonAddress : typing_ == Typing::RaUser ? tr::raUser : typing_ == Typing::Search || typing_ == Typing::Media ? tr::tubeSearch : tr::raPassword;
    ui.fit(t(what), W / 2, y + 30, w - 80, { c.body, 24, c.text }, Align::Center); ui.fill(x + 48, y + 80, w - 96, 72, c.surface, 12 * c.round); ui.line(x + 48, y + 80, w - 96, 72, c.accent, 12 * c.round, 2);
    ui.fit((typing_ == Typing::RaPassword ? std::string(typed_.size(), '*') : typed_) + (std::fmod(time, 1.f) < .5f ? "|" : " "), x + 72, y + 98, w - 150, { Mono, 30, c.heading });
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 10; ++i) {
        const float kx = x + 48 + float(i) * (key + gap), ky = y + 184 + float(j) * (key + gap); const bool on = i == keyX_ && j == keyY_; const char ch = kKeys[sheet_][j][i]; const Color ink = on ? c.accentInk : c.text;
        ui.fill(kx, ky, key, key, on ? c.accent : c.surface, 14 * c.round); ui.line(kx, ky, key, key, on ? c.accent2 : c.border, 14 * c.round, on ? 2.6f : 1.3f);
        if (ch == ' ') { ui.fill(kx + 24, ky + 58, key - 48, 4, ink); ui.fill(kx + 24, ky + 46, 4, 14, ink); ui.fill(kx + key - 28, ky + 46, 4, 14, ink); } else ui.text(std::string(1, ch), kx + key / 2, ky + 26, { MonoBold, 34, ink }, Align::Center);
    }
    hints({ { "×", t(tr::choose) }, { "□", t(tr::typeDelete) }, { "△", "␣" }, { "L1", "" }, { "R1", sheet_ == 0 ? "ABC" : sheet_ == 1 ? "#+=" : "abc" }, { "≡", t(tr::typeDone) }, { "○", t(tr::back) } }, H - 62);
}

// ---- a card with a text and choices below it

void App::card(const std::string &title, const std::string &text, const std::vector<std::string> &choices, int on) {
    const Theme &c = th(); const float w = 1060, x = (W - w) / 2, r = 22 * c.round, th1 = ui.wrap(text, 0, 0, w - 140, { c.body, 24 }, Align::Center, 0, true), h = 176 + th1 + float(choices.size()) * 74, y = (H - h) / 2 - 10;
    ui.fill(0, 0, W, H, rgb(0, .45f)); ui.fill(x, y, w, h, c.surfaceDeep.alpha(.98f), r); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), r, 1.8f);
    ui.fit(title, W / 2, y + 34, w - 80, { c.head, 40 * c.headScale, c.heading, { 0, 0, 0, 0 }, 0, c.headCaps }, Align::Center); ui.wrap(text, W / 2, y + 108, w - 140, { c.body, 24, c.text }, Align::Center);
    for (int i = 0; i < int(choices.size()); ++i) primary(W / 2 - 260, y + 136 + th1 + float(i) * 74, 520, 58, choices[size_t(i)], i == on);
}

// ---- netplay

std::string App::netText() const {
    switch (retro.net()) {
    case Netplay::Waiting: return std::string(t(tr::netWaiting)) + " " + netHere_;
    case Netplay::Connecting: return t(tr::netConnecting);
    case Netplay::Playing: return std::to_string(retro.ping()) + " ms";
    default: return "";
    }
}
void App::netPress(uint32_t b, int dy) {
    const bool on = retro.net() != Netplay::Off; const int n = on ? 1 : 2; netRow_ = std::clamp(netRow_ + dy, 0, n - 1);
    if (b == PAD_CIRCLE) netOpen_ = false;
    if (b != PAD_CROSS) return;
    if (on) { retro.netStop(); netOpen_ = false; }
    else if (netRow_ == 0) { netHere_ = net::here(); retro.host(); netOpen_ = menu_ = false; waitRelease_ = true; }
    else type(Typing::Host, set.host);
}
void App::drawNet() {
    const bool on = retro.net() != Netplay::Off;
    card(t(tr::netTitle), on ? netText() : t(tr::netHint), on ? std::vector<std::string>{ t(tr::netStop) } : std::vector<std::string>{ t(tr::netHost), t(tr::netJoin) }, on ? 0 : netRow_);
    hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 62);
}

// ---- where a game can be saved, and which button does what in it

void App::drawSlot(float x, float y) {
    const Theme &c = th(); if (size_t(slot_) >= slots_.size()) return;
    const RetroPlayer::Slot &s = slots_[size_t(slot_)]; const float w = 440, h = 410, pw = w - 40, ph = 300; ui.fill(x, y, w, h, c.surfaceDeep.alpha(.95f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f); ui.fill(x + 20, y + 20, pw, ph, rgb(0), 10 * c.round);
    const auto l = coverLayer.find("file:" + s.picture);
    if (s.used && !s.picture.empty() && l != coverLayer.end()) {      // (a picture lies at the top of a square, in the middle)
        const float shape = std::clamp(playAspect, 1.f / 3, 2.f), tall[4] = { .5f - shape / 2, 0, .5f + shape / 2, 1 }, wide[4] = { 0, 0, 1, 1 / shape }, fw = std::min(pw, ph * shape), fh = fw / shape; ui.picture(Cover, x + 20 + (pw - fw) / 2, y + 20 + (ph - fh) / 2, fw, fh, float(l->second), rgb(0xffffff), 0, shape < 1 ? tall : wide);
    } else ui.icon(s.used ? icon::save : icon::close, x + w / 2 - 32, y + 20 + ph / 2 - 32, 64, c.dim);
    std::string when; if (s.used) { const long long m = std::max(0ll, (static_cast<long long>(std::time(nullptr)) - s.when) / 60); when = m < 1 ? t(tr::justNow) : t(tr::ago); const std::string n = m < 60 ? std::to_string(m) + " min" : m < 60 * 48 ? std::to_string(m / 60) + " h" : std::to_string(m / 1440) + " d"; if (const size_t p = when.find("%1"); p != std::string::npos) when.replace(p, 2, n); }
    ui.fit(std::to_string(slot_ + 1) + "   " + (s.used ? when : t(tr::emptySlot)), x + w / 2, y + ph + 48, w - 40, { c.strong, 26, s.used ? c.heading : c.label }, Align::Center);
}

void App::padPress(uint32_t b, int dy, uint32_t held) {
    const uint32_t before = padBefore_, pressed = held & ~before; padBefore_ = held;
    if (padAsks_) {                                    // the next one that is pressed
        for (const int k : buttons::kOnes) if (pressed >> k & 1) { buttons::give(padOf(), buttons::kOnes[size_t(padRow_)], k); padAsks_ = false; save(); return; }
        return;
    }
    if (dy) padRow_ = std::clamp(padRow_ + dy, 0, int(buttons::kOnes.size()) - 1);
    if (b & PAD_CIRCLE) padOpen_ = false; else if (b & PAD_SQUARE) { padOf() = buttons::usual(); save(); } else if (b & PAD_CROSS) padAsks_ = true;
}
void App::drawPad() {
    const Theme &c = th(); const float w = 720, rowH = 66, h = float(buttons::kOnes.size()) * rowH + 160, x = (W - w) / 2, y = (H - h) / 2 - 20; const buttons::Map &m = padOf(); ui.fill(0, 0, W, H, rgb(0, .5f)); ui.fill(x, y, w, h, c.surfaceDeep.alpha(.98f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f);
    ui.fit(t(tr::padTitle), W / 2, y + 26, w - 80, { c.strong, 30, c.heading }, Align::Center); ui.fit(t(padAsks_ ? tr::padPress : tr::padHow), W / 2, y + 70, w - 80, { c.body, 21, padAsks_ ? c.accent2 : c.label }, Align::Center);
    for (int i = 0; i < int(buttons::kOnes.size()); ++i) {
        const int k = buttons::kOnes[size_t(i)]; const float ry = y + 118 + float(i) * rowH; const bool on = i == padRow_; if (on) { ui.fill(x + 16, ry + 3, w - 32, rowH - 6, c.accent.alpha(.22f), 13 * c.round); ui.line(x + 16, ry + 3, w - 32, rowH - 6, c.accent, 13 * c.round, 2.4f); }
        ui.text(buttons::kNames[k], x + 90, ry + 17, { c.strong, 27, c.text }); if (on && padAsks_) ui.text("…", x + w - 130, ry + 14, { c.strong, 30, c.accent2 }, Align::Center); else button(buttons::kOurs[m[size_t(k)]], x + w - 150, ry + 14, 38);
    }
    if (!padAsks_) hints({ { "×", t(tr::padChange) }, { "□", t(tr::padUsual) }, { "○", t(tr::back) } }, H - 62);
}

// ---- RetroAchievements

void App::raPress(uint32_t b) {
    if (b == PAD_CIRCLE) raOpen_ = false;
    if (b != PAD_CROSS || ra.busy()) return;
    if (ra.user().empty()) type(Typing::RaUser, raUser_); else { ra.signOut(); raUser_.clear(); }
}
void App::drawRa() {
    const std::string user = ra.user(), error = ra.error(); const bool busy = ra.busy(); std::string text = user.empty() ? t(tr::raHint) : t(tr::raSignedInAs);
    if (const size_t p = text.find("%1"); p != std::string::npos) text.replace(p, 2, user);
    if (busy) text = t(tr::mediaWait); else if (!error.empty()) text = std::string(t(tr::raFailed)) + ": " + error;
    card("RetroAchievements", text, busy ? std::vector<std::string>{} : std::vector<std::string>{ t(user.empty() ? tr::raSignIn : tr::raSignOut) }, 0);
    if (busy) hints({ { "○", t(tr::back) } }, H - 58); else hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 62);
}

}  // namespace vey
