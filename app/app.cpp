#include "app.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include <sys/stat.h>

#include "../ps5/src/platform.h"
#include "pacing.h"
#include "ui_icons.h"

#define VEYAMUX_VERSION "0.2"

namespace vey {

namespace {
constexpr float K = 1.2f;                              // VeyAmux's measures on a 1080 line screen
constexpr float W = 1920, H = 1080;
constexpr uint32_t kDirections = PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN;
struct Entry { uint32_t icon; const Text *title, *sub; };
const Entry kEntries[3] = { { icon::gamepad, &tr::games, &tr::gamesSub }, { icon::sparkles, &tr::gen, &tr::genSub }, { icon::system, &tr::settings, &tr::settingsSub } };
struct Preset { const char *name; int rate, wanted; };
constexpr int kPresetCount = 4;
const Preset kPresets[kPresetCount] = { { "30 → 60 fps", 30, 60 }, { "30 → 120 fps", 30, 120 }, { "40 → 120 fps", 40, 120 }, { "60 → 120 fps", 60, 120 } };
constexpr int kColumns = 6;
}

void App::load() {
    std::ifstream f(settingsPath);
    for (std::string key; f >> key;) {
        int v = 0;
        if (!(f >> v)) break;
        if (key == "theme") set.theme = std::clamp(v, 0, ThemeCount - 1);
        else if (key == "language") set.language = std::clamp(v, 0, 7);
        else if (key == "volume") set.volume = std::clamp(v, 0, 10);
        else if (key == "music") set.music = v != 0;
        else if (key == "moving") set.moving = v != 0;
    }
}
void App::save() const {
    if (test) return;
    const std::string part = settingsPath + ".new";
    { std::ofstream f(part);
      f << "theme " << set.theme << "\nlanguage " << set.language << "\nvolume " << set.volume << "\nmusic " << int(set.music) << "\nmoving " << int(set.moving) << "\n";
      if (!f.flush()) return; }
    chmod(part.c_str(), 0666);                         // (the console's FTP server is another process)
    std::rename(part.c_str(), settingsPath.c_str());
}

void App::go(Page p) {
    if (p == Page::GameList) { games.refresh(); picked_ = 0; scroll_ = 0; }
    if (p == Page::Settings) setting_ = 0;
    page = p; changed = true; glowTime_ = 0;
}
void App::startDemo(int preset) {
    demo.rate = kPresets[preset].rate; demo.wanted = kPresets[preset].wanted; demo.compare = true; demo.slow = false; demo.restart = true; demo.ms = 0; option_ = 0;
    go(Page::Demo);
}
void App::theme(int step) { set.theme = (set.theme + step + ThemeCount) % ThemeCount; fade_ = 1; backdropStale = true; changed = true; save(); }

void App::input(uint32_t held, uint32_t pressed) {
    // a direction that is held repeats
    const uint32_t direction = held & kDirections;
    if (direction != repeating_) { const uint32_t fresh = direction & ~repeating_; repeating_ = direction; repeat_ = 0.38f; pressed = (pressed & ~kDirections) | (pressed & kDirections) | fresh; }
    else if (direction && repeat_ <= 0) { pressed |= direction; repeat_ = 0.10f; }
    if (leaving_ >= 0) return;                         // (a game is starting)
    for (const uint32_t b : { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_L1, PAD_R1, PAD_TRIANGLE, PAD_SQUARE, PAD_CROSS, PAD_CIRCLE, PAD_OPTIONS })
        if (pressed & b) press(b);
}

void App::press(uint32_t b) {
    if (b != PAD_CROSS) glowTime_ = 0;
    if (b == PAD_TRIANGLE && page != Page::Demo) { set.music = !set.music; changed = true; save(); return; }
    if ((b == PAD_L1 || b == PAD_R1) && page != Page::Demo) { theme(b == PAD_L1 ? -1 : 1); return; }
    const int dx = b == PAD_LEFT ? -1 : b == PAD_RIGHT ? 1 : 0, dy = b == PAD_UP ? -1 : b == PAD_DOWN ? 1 : 0;
    switch (page) {
    case Page::Start: {
        const bool terminal = set.theme == Code;       // its entries lie below each other
        if (row_ == 0 && terminal) {
            if (dy) { col_ += dy; if (col_ > 2) { row_ = 1; col_ = 0; } col_ = std::max(col_, 0); }
        } else if (dy > 0 && row_ == 0) row_ = 1;
        else if (dy < 0 && row_ == 1) { row_ = 0; col_ = terminal ? 2 : std::min(col_, 2); }
        if (dx && !(row_ == 0 && terminal)) col_ = std::clamp(col_ + dx, 0, row_ == 1 ? kPresetCount - 1 : 2);
        if (b == PAD_CROSS) { if (row_ == 1) startDemo(col_); else if (col_ == 0) go(Page::GameList); else if (col_ == 1) startDemo(1); else go(Page::Settings); }
        break; }
    case Page::GameList: {
        const int n = int(list_.size());
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        if (b == PAD_SQUARE || (b == PAD_CROSS && n == 0)) { games.refresh(); break; }
        if (n == 0) break;
        if (dx) picked_ = std::clamp(picked_ + dx, 0, n - 1);
        if (dy > 0) picked_ = picked_ / kColumns < (n - 1) / kColumns ? std::min(picked_ + kColumns, n - 1) : picked_;
        if (dy < 0 && picked_ >= kColumns) picked_ -= kColumns;
        if (b == PAD_CROSS) { games.start(list_[size_t(picked_)].id); leaving_ = 0; }
        break; }
    case Page::Demo: {
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        option_ = std::clamp(option_ + dx, 0, 3);
        const int step = b == PAD_CROSS || dy < 0 ? 1 : dy > 0 ? -1 : 0;
        if (!step) break;
        if (option_ == 0) { static const int rates[3] = { 30, 40, 60 }; const int now = int(std::find(rates, rates + 3, demo.rate) - rates); demo.rate = rates[(now + step + 3) % 3]; demo.restart = true; }
        else if (option_ == 1) { const std::vector<int> out = outputRates(demo.rate, int(refresh)); const int n = int(out.size()), now = int(std::find(out.begin(), out.end(), outputRate(demo.wanted, demo.rate, int(refresh))) - out.begin()); demo.wanted = out[size_t((now + step + n) % n)]; }
        else if (option_ == 2) demo.compare = !demo.compare;
        else { demo.slow = !demo.slow; demo.restart = true; }
        break; }
    case Page::Settings:
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        setting_ = std::clamp(setting_ + dy, 0, 5);
        if (b == PAD_CROSS && setting_ == 5) { quit = true; break; }
        if (const int step = dx ? dx : b == PAD_CROSS ? 1 : 0) {
            if (setting_ == 0) { theme(step); break; }
            if (setting_ == 1) set.language = (set.language + step + 8) % 8;
            else if (setting_ == 2) set.music = !set.music;
            else if (setting_ == 3) set.volume = b == PAD_CROSS ? (set.volume + 1) % 11 : std::clamp(set.volume + step, 0, 10);
            else if (setting_ == 4) { set.moving = !set.moving; backdropStale = true; }
            else break;
            changed = true; save();
        }
        break;
    }
}

void App::update(float dt) {
    time += dt; glowTime_ += dt; repeat_ -= dt;
    fade_ = std::max(0.f, fade_ - dt * 3.f);
    coversWanted.clear();
    if (page != Page::GameList) return;
    state_ = games.state(); list_ = games.list();
    picked_ = std::clamp(picked_, 0, std::max(0, int(list_.size()) - 1));
    const float target = float(std::max(0, std::min(picked_ / kColumns, (int(list_.size()) + kColumns - 1) / kColumns - 2)));
    scroll_ += (target - scroll_) * (1.f - std::exp(-dt * 14.f));
    if (std::fabs(target - scroll_) < 0.002f) scroll_ = target;
    const int from = std::max(0, int(scroll_) - 1) * kColumns;
    for (int i = from; i < std::min(int(list_.size()), from + 5 * kColumns); ++i) if (list_[size_t(i)].icon) coversWanted.push_back(list_[size_t(i)].id);
    if (leaving_ >= 0) {                               // the helper starts the game when VeyAmux is gone
        leaving_ += dt;
        const Games::Launch l = games.launch();
        if (l == Games::Launch::Accepted && leaving_ > 0.6f) quit = true;
        if (l == Games::Launch::Refused && leaving_ > 3.f) leaving_ = -1;
    }
}

// ---- what every page shares

void App::backdrop(float dim) {
    const Theme &c = th();
    ui.picture(Backdrop, 0, 0, W, H, 0);
    if (set.theme != Retro) ui.shape(FillDown, 0, H * .55f, W, H * .45f, c.accent.alpha(0), c.accent.alpha(.13f));
    if (dim > 0) ui.fill(0, 0, W, H, set.theme == Retro ? rgb(0x2b2b2b, dim) : c.bg.alpha(dim));
    if (fade_ > 0) ui.fill(0, 0, W, H, c.bg.alpha(fade_));
}

void App::top() {
    const Theme &c = th();
    const bool plate = page == Page::Start;            // (the other pages lie on a dimmed background)
    const Color ink = plate ? c.backHeading : c.heading;
    ui.picture(Logo, 34, 28, 52, 52, float(set.theme));
    const float size = 34 * c.headScale, w = ui.text("VeyAmux", 102, 54 - size * 0.625f, { c.head, size, ink, set.theme == Retro && plate ? Color{ 0, 0, 0, 0 } : c.bg.alpha(.8f), 3, c.headCaps });
    ui.text("PS5 " VEYAMUX_VERSION, 118 + w, 42, { c.body, 19, plate ? c.backText : c.label, set.theme == Retro && plate ? Color{ 0, 0, 0, 0 } : c.bg.alpha(.8f), 3 });
}

void App::button(const char *glyph, float x, float y, float size) {
    const Theme &c = th();
    const bool wide = std::strlen(glyph) == 2 && (glyph[0] == 'L' || glyph[0] == 'R');   // L1, R1
    const float w = wide ? size * 1.5f : size;
    ui.fill(x, y, w, size, rgb(0x101014, .75f), wide ? size * .3f : size / 2);
    ui.line(x, y, w, size, c.text.alpha(.55f), wide ? size * .3f : size / 2, 1.6f);
    ui.text(glyph, x + w / 2, y + size / 2 - (wide ? size * .34f : size * .46f), { wide ? Bold : MonoBold, size * (wide ? .54f : .74f), c.text }, Align::Center);
}

void App::hints(const std::vector<Hint> &list, float y) {
    const Theme &c = th();
    const Ui::Style s{ c.body, 19, c.text };
    float w = 0;
    for (const Hint &h : list) w += (h.button[1] == '1' ? 42.f : 28.f) + (h.text[0] ? 10 + ui.width(h.text, s) + 34 : 8);
    float x = (W - w + 34) / 2;
    for (const Hint &h : list) {
        button(h.button, x, y, 28);
        x += h.button[1] == '1' ? 42 : 28;
        if (h.text[0]) x += 10 + ui.text(h.text, x + 10, y + 2, s) + 34; else x += 8;
    }
}

void App::primary(float x, float y, float w, float h, const std::string &text, bool lit) {
    const Theme &c = th();
    const float r = h / 2 * c.round;
    if (lit) { if (set.theme != Retro) ui.glow(x, y, w, h, c.accent.alpha(.55f), r, 14); ui.shape(FillRight, x, y, w, h, c.g0, c.g1, r); }
    else { ui.fill(x, y, w, h, c.surfaceDeep.alpha(.92f), r); ui.line(x, y, w, h, c.accent.alpha(.5f), r, 1.5f); }
    if (set.theme == Retro) ui.line(x, y, w, h, rgb(0), r, 2.5f);
    const Ui::Style s{ c.headCaps ? c.head : c.strong, 20 * (c.headCaps ? .72f : 1.f), lit ? c.accentInk : c.text };
    ui.fit(text, x + w / 2, y + (h - Ui::lineHeight(s)) / 2, w - 24, s, Align::Center);
}

// ---- the start page

float App::tilesHeight() const { return (set.theme == Vice ? 196.f : set.theme == Code ? 34.f + 58 + 3 * 54 + 10 : set.theme == Inferno ? 268.f : 238.f) * K; }

void App::tiles(float y) {
    const Theme &c = th();
    const auto lit = [&](int i) { return row_ == 0 && col_ == i; };
    if (set.theme == Vice) {                           // neon signs of dark glass, each in its own colour
        static const Color neon[3] = { rgb(0xff4f9a), rgb(0x3fe0d0), rgb(0xffa94d) };
        const float w = 300 * K, h = 196 * K, gap = 24 * K, r = 18 * K; float x = (W - 3 * w - 2 * gap) / 2;
        for (int i = 0; i < 3; ++i, x += w + gap) {
            const bool on = lit(i); const float pulse = on ? .75f + .10f * std::sin(glowTime_ * 3.f) : .30f;
            ui.glow(x, y, w, h, neon[i].alpha(pulse), r, on ? 22 : 12, 4);
            ui.fill(x, y, w, h, rgb(0x0d0716, .86f), r); ui.shape(FillDown, x, y, w, h, neon[i].alpha(on ? .20f : .05f), neon[i].alpha(on ? .30f : .10f), r); ui.line(x, y, w, h, on ? mix(neon[i], rgb(0xffffff), .25f) : neon[i], r, on ? 4 : 2.6f);
            ui.icon(kEntries[i].icon, x + w / 2 - 34, y + 34, 68, neon[i]);
            ui.fit(t(*kEntries[i].title), x + w / 2, y + 112, w - 36, { Bold, 27, rgb(0xffffff) }, Align::Center);
            ui.wrap(t(*kEntries[i].sub), x + w / 2, y + 154, w - 44, { Body, 19, rgb(0xe0d3f5) }, Align::Center, 2);
        }
    } else if (set.theme == Code) {                    // a terminal with a numbered list
        const float w = 960 * K, x = (W - w) / 2, h = tilesHeight();
        ui.fill(x, y, w, h, rgb(0x020a04, .93f), 8); ui.fill(x, y, w, 34 * K, rgb(0x0b2a13), 8); ui.line(x, y, w, h, c.accent.alpha(.45f), 8, 1.5f);
        for (int i = 0; i < 3; ++i) { ui.fill(x + 18 + float(i) * 19, y + 15, 11, 11, i == 0 ? c.accent : c.accent.alpha(.15f), 6); ui.line(x + 18 + float(i) * 19, y + 15, 11, 11, c.accent2, 6, 1.2f); }
        ui.text("veyamux", W / 2, y + 11, { Mono, 16, c.label }, Align::Center);
        float q = x + 26; q += ui.text("$ ", q, y + 34 * K + 17, { MonoBold, 29, c.accent }); q += ui.text(t(tr::headline), q, y + 34 * K + 17, { MonoBold, 29, c.heading });
        if (!set.moving || std::fmod(time, 1.06f) < .53f) ui.fill(q + 12, y + 34 * K + 19, 16, 32, c.accent);
        for (int i = 0; i < 3; ++i) {
            const float ry = y + (34 + 58 + float(i) * 54) * K, rh = 54 * K; const bool on = lit(i); const Color ink = on ? c.accentInk : c.heading;
            if (on) ui.fill(x + 2, ry, w - 4, rh, c.accent); else if (i % 2 == 0) ui.fill(x + 2, ry, w - 4, rh, c.accent.alpha(.07f));
            ui.text("[" + std::to_string(i + 1) + "]", x + 26, ry + 18, { MonoBold, 22, on ? c.accentInk : c.accent2 }); ui.icon(kEntries[i].icon, x + 88, ry + 17, 31, on ? c.accentInk : c.accent);
            ui.fit(t(*kEntries[i].title), x + 138, ry + 18, 340, { MonoBold, 22, ink }); ui.fit(t(*kEntries[i].sub), x + 500, ry + 20, w - 530, { Mono, 18, on ? c.accentInk : c.label });
        }
    } else if (set.theme == Inferno) {                 // banners that glow from below
        const float w = 268 * K, h = 268 * K, gap = 30 * K; float x = (W - 3 * w - 2 * gap) / 2;
        for (int i = 0; i < 3; ++i, x += w + gap) {
            const bool on = lit(i);
            if (on) ui.glow(x, y, w, h, c.accent2.alpha(.45f + .08f * std::sin(glowTime_ * 3.f)), 0, 26, 4);
            ui.shape(FillDown, x, y, w, h * .55f, rgb(0x0d0504, .95f), rgb(0x1a0806, .95f)); ui.shape(FillDown, x, y + h * .55f, w, h * .45f, rgb(0x1a0806, .95f), on ? rgb(0xa3260c, .95f) : rgb(0x4a120a, .95f));
            ui.line(x, y, w, h, on ? c.accent2 : rgb(0x5a2016), 0, on ? 2.4f : 1.4f); ui.fill(x - 8, y - 5, w + 16, 6, on ? c.accent2 : rgb(0x8a3a1c)); ui.line(x + 9, y + 9, w - 18, h - 18, rgb(0xffb08a, .2f), 0, 1.2f);
            ui.icon(kEntries[i].icon, x + w / 2 - 39, y + 42, 78, on ? rgb(0xffd9a0) : rgb(0xff9a4a)); ui.fit(t(*kEntries[i].title), x + w / 2, y + 144, w - 40, { Capitals, 28, c.heading }, Align::Center);
            ui.fill(x + w / 2 - 32, y + 194, 64, 2.4f, c.accent2); ui.wrap(t(*kEntries[i].sub), x + w / 2, y + 212, w - 48, { Body, 19, rgb(0xf0d3c3) }, Align::Center, 3);
        }
    } else {                                           // cartridges
        const float w = 276 * K, h = 238 * K, gap = 34 * K; float x = (W - 3 * w - 2 * gap) / 2;
        for (int i = 0; i < 3; ++i, x += w + gap) {
            const bool on = lit(i); const float cy = y - (on ? 9 : 0); const Color black = rgb(0x1c1c1c);
            ui.fill(x + 8, y + 10, w, h - 17, rgb(0x302a20, .28f));
            ui.fill(x, cy, w, h - 17, rgb(0x565656)); ui.fill(x + 3, cy + 3, w - 6, 4, rgb(0xffffff, .3f)); ui.line(x, cy, w, h - 17, on ? c.accent : black, 0, on ? 4 : 2.5f);
            for (int g = 0; g < 4; ++g) { ui.fill(x + 22, cy + 18 + float(g) * 9, w - 44, 4, rgb(0x333333)); ui.fill(x + 22, cy + 22 + float(g) * 9, w - 44, 1.2f, rgb(0xffffff, .2f)); }
            const float lx = x + 17, ly = cy + 60, lw = w - 34, lh = h - 77 - 17;
            ui.fill(lx, ly, lw, lh, on ? rgb(0xfffaf0) : rgb(0xe6dfcd)); ui.fill(lx, ly, lw, 38, c.accent); ui.line(lx, ly, lw, lh, black, 0, 2.5f);
            ui.fit(t(*kEntries[i].title), x + w / 2, ly + 9, lw - 20, { Pixel, 16, rgb(0xffffff), {}, 0, true }, Align::Center); ui.icon(kEntries[i].icon, x + w / 2 - 28, ly + 48, 56, rgb(0x2b2b2b));
            ui.wrap(t(*kEntries[i].sub), x + w / 2, ly + 112, lw - 24, { Body, 18, rgb(0x3a362e) }, Align::Center, 3);
            ui.fill(x + 31, cy + h - 18, w - 62, 16, rgb(0x444444)); ui.line(x + 31, cy + h - 18, w - 62, 16, black, 0, 2.5f);
            for (int g = 0; g < 14; ++g) ui.fill(x + w / 2 - 91 + float(g) * 13.4f, cy + h - 13, 8, 6, rgb(0xc9a54a));
        }
    }
}

void App::drawStart() {
    const Theme &c = th();
    backdrop(); top();
    const Color edge = set.theme == Retro ? Color{ 0, 0, 0, 0 } : c.bg.alpha(.85f);
    const bool headline = set.theme != Code;
    const Ui::Style try1{ c.strong, 22, set.theme == Retro ? c.backHeading : c.text, edge, 3 }, try2{ c.body, 19, set.theme == Retro ? c.backText : c.text, edge, 3 };
    const float tryH = ui.wrap(t(tr::trySub), 0, 0, 960, try2, Align::Center, 0, true), all = (headline ? 92.f : 0.f) + tilesHeight() + 44 + 44 + tryH + 18 + 54;
    float y = std::max(110.f, (H - 150 - all) / 2 + 30);
    if (headline) { ui.fit(t(tr::headline), W / 2, y, 1500, { c.head, 50 * c.headScale, c.backHeading, edge, 4, c.headCaps }, Align::Center); y += 92; }
    tiles(y); y += tilesHeight() + 44;
    if (set.theme != Retro) ui.fill(W / 2 - 510, y - 14, 1020, 44 + tryH + 24, c.bg.alpha(.58f), 14 * c.round);
    const float tw = ui.width(t(tr::tryTitle), try1);
    if (set.theme != Retro) ui.icon(icon::waves, W / 2 - tw / 2 - 40, y - 1, 28, c.text);
    ui.text(t(tr::tryTitle), W / 2, y, try1, Align::Center); y += 40;
    ui.wrap(t(tr::trySub), W / 2, y, 960, try2, Align::Center); y += tryH + 22;
    for (int i = 0; i < kPresetCount; ++i) primary(W / 2 - 443 + float(i) * 226, y, 208, 50, kPresets[i].name, row_ == 1 && col_ == i);

    // the dock: the themes, and what the pad does
    const float dw = 1010, dh = 112, dx = (W - dw) / 2, dy = H - dh - 18;
    ui.fill(dx, dy, dw, dh, c.overlay, 18 * c.round); ui.line(dx, dy, dw, dh, c.border, 18 * c.round, set.theme == Retro ? 2.5f : 1.5f);
    const float cw = 150, start = W / 2 - 2 * cw - 18;
    button("L1", start - 62, dy + 18, 28); button("R1", start + 4 * cw + 36 + 20, dy + 18, 28);
    for (int i = 0; i < ThemeCount; ++i) {
        const Theme &p = kThemes[i]; const float x = start + float(i) * (cw + 12); const bool on = i == set.theme;
        ui.fill(x, dy + 11, cw, 42, p.surface, 12 * c.round); ui.line(x, dy + 11, cw, 42, on ? p.accent : c.border, 12 * c.round, on ? 2.6f : 1.2f);
        const float n = ui.width(p.title, { c.body, 18 }); ui.picture(Logo, x + (cw - n - 32) / 2, dy + 20, 24, 24, float(i)); ui.text(p.title, x + (cw - n - 32) / 2 + 32, dy + 20, { on ? c.strong : c.body, 18, p.text });
    }
    hints({ { "×", t(tr::choose) }, { "△", (std::string(t(tr::musicHint)) + ": " + t(set.music ? tr::on : tr::off)).c_str() } }, dy + 70);
}

// ---- the installed games

void App::drawGames() {
    const Theme &c = th();
    backdrop(.62f); top();
    ui.text(t(tr::games), 96, 108, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    if (list_.empty()) {
        const bool none = state_ == Games::State::NoHelper;
        const float w = 940, x = (W - w) / 2, text = none ? ui.wrap(t(tr::noHelperSub), 0, 0, w - 120, { c.body, 24 }, Align::Center, 0, true) : 0, h = 220 + text + (state_ == Games::State::Looking ? 0.f : 80.f), y = (H - h) / 2;
        ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
        ui.icon(none ? icon::sys_console : icon::gamepad, W / 2 - 40, y + 36, 80, c.accent2);
        ui.fit(t(none ? tr::noHelper : state_ == Games::State::Looking ? tr::looking : tr::noGames), W / 2, y + 136, w - 80, { c.strong, 32, c.heading }, Align::Center);
        if (none) ui.wrap(t(tr::noHelperSub), W / 2, y + 194, w - 120, { c.body, 24, c.text }, Align::Center);
        if (state_ != Games::State::Looking) primary(W / 2 - 150, y + h - 86, 300, 56, t(tr::again), true);
        hints({ { "×", t(tr::again) }, { "○", t(tr::back) } }, H - 62);
        return;
    }
    const float size = 252, gap = 30, left = (W - kColumns * size - (kColumns - 1) * gap) / 2, first = 196, rowH = size + 74;
    for (int i = 0; i < int(list_.size()); ++i) {
        const float x = left + float(i % kColumns) * (size + gap), y = first + (float(i / kColumns) - scroll_) * rowH;
        if (y < 40 || y > 920) continue;
        const float a = std::clamp(std::min((y - 60) / 100, (900 - y) / 100), 0.f, 1.f); const bool on = i == picked_; const Game &g = list_[size_t(i)];
        const float grow = on ? 10 + 2 * std::sin(glowTime_ * 3.f) : 0, r = 18 * c.round;
        if (on) ui.glow(x - grow, y - grow, size + 2 * grow, size + 2 * grow, c.accent.alpha(.8f * a), r, 24, 5);
        ui.fill(x - grow, y - grow, size + 2 * grow, size + 2 * grow, c.surface.alpha(a), r);
        const auto l = coverLayer.find(g.id);
        if (l != coverLayer.end()) ui.picture(Cover, x - grow, y - grow, size + 2 * grow, size + 2 * grow, float(l->second), rgb(0xffffff, a), r);
        else { ui.icon(icon::gamepad, x + size / 2 - 42, y + 58, 84, c.dim.alpha(a)); ui.wrap(g.name, x + size / 2, y + 158, size - 36, { c.body, 19, c.label.alpha(a) }, Align::Center, 3); }
        ui.line(x - grow, y - grow, size + 2 * grow, size + 2 * grow, on ? c.accent.alpha(a) : c.border.alpha(a), r, on ? 4 : 1.5f);
        std::string name = g.name; const Ui::Style s{ on ? c.strong : c.body, 20, (on ? c.heading : c.text).alpha(a), c.bg.alpha(.7f * a), 2 };
        if (ui.width(name, s) > size) { while (!name.empty() && ui.width(name + "…", s) > size) { do name.pop_back(); while (!name.empty() && (uint8_t(name.back()) & 0xC0) == 0x80); if (!name.empty() && uint8_t(name.back()) >= 0xC0) name.pop_back(); } name += "…"; }
        ui.text(name, x + size / 2, y + size + 18, s, Align::Center);
    }
    // the one picked, at the foot
    const Game &g = list_[size_t(picked_)];
    ui.shape(FillDown, 0, H - 210, W, 210, c.bg.alpha(0), c.bg.alpha(.95f));
    std::string why; const Games::Launch l = games.launch(&why); const bool failed = leaving_ >= 0 && l == Games::Launch::Refused;
    ui.fit(leaving_ >= 0 ? (failed ? std::string(t(tr::refused)) + (why.empty() ? "" : " (" + why + ")") : t(tr::starting) + std::string("  ") + g.name) : g.name, W / 2, H - 122, 1500, { c.strong, 32, failed ? c.accent2 : c.heading }, Align::Center);
    hints({ { "×", t(tr::start) }, { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58);
}

// ---- the frame generation demo

void App::drawDemo() {
    const Theme &c = th();
    const Color glass = rgb(0x08070c, .72f), white = rgb(0xffffff);
    if (!demo.ok) {
        ui.fill(0, 0, W, H, c.bg); top();
        ui.fit(t(tr::noNetwork), W / 2, H / 2 - 30, 1500, { c.strong, 34, c.heading }, Align::Center); hints({ { "○", t(tr::back) } }, H - 62);
        return;
    }
    ui.picture(PictureB, 0, 0, W, H, 0);
    const auto tag = [&](float x, const std::string &a, const std::string &b, bool ours, Align side) {
        const float w = std::max(ui.width(a, { c.body, 22 }), ui.width(b, { c.strong, 40 })) + 56, at = side == Align::Right ? x - w : x;
        ui.fill(at, 40, w, 116, glass, 18 * c.round); ui.line(at, 40, w, 116, ours ? c.accent : white.alpha(.25f), 18 * c.round, ours ? 2.6f : 1.4f);
        ui.text(a, at + w / 2, 54, { c.body, 22, white.alpha(.85f) }, Align::Center); ui.text(b, at + w / 2, 88, { c.strong, 40, ours ? c.accent2 : white }, Align::Center);
    };
    if (demo.compare) {
        const float half[4] = { 0, 0, .5f, 1 };
        ui.picture(PictureA, 0, 0, W / 2, H, 0, {}, 0, half); ui.fill(W / 2 - 1.5f, 0, 3, H, white.alpha(.85f));
        tag(48, t(tr::without), std::to_string(demo.rate) + " fps", false, Align::Left);
    }
    tag(W - 48, t(tr::with), std::to_string(demo.shown) + " fps", true, Align::Right);
    // the controls
    const std::string factor = std::to_string(demo.shown / demo.rate) + (demo.shown % demo.rate ? ".5×" : "×");   // (40 fps on 60 Hz)
    const struct { const Text *name; std::string value; } o[4] = { { &tr::gameRate, std::to_string(demo.rate) + " fps" }, { &tr::factor, factor },
        { &tr::split, t(demo.compare ? tr::on : tr::off) }, { &tr::slow, t(demo.slow ? tr::on : tr::off) } };
    const float w = 268, gap = 16, x0 = (W - 4 * w - 3 * gap) / 2, y = H - 178;
    ui.fill(x0 - 24, y - 20, 4 * w + 3 * gap + 48, 184, glass, 22 * c.round);
    for (int i = 0; i < 4; ++i) {
        const float x = x0 + float(i) * (w + gap); const bool on = option_ == i;
        ui.fill(x, y, w, 86, on ? c.surface.alpha(.95f) : c.surfaceDeep.alpha(.75f), 14 * c.round); ui.line(x, y, w, 86, on ? c.accent : white.alpha(.14f), 14 * c.round, on ? 3 : 1.2f);
        ui.fit(t(*o[i].name), x + w / 2, y + 10, w - 24, { c.body, 19, c.label }, Align::Center); ui.fit(o[i].value, x + w / 2, y + 38, w - 24, { c.strong, 27, white }, Align::Center);
    }
    char ms[96]; std::snprintf(ms, sizeof(ms), "%.1f ms %s", double(demo.ms), t(tr::perFrame));
    if (demo.ms > 0) ui.text(ms, W - 60, 166, { c.body, 19, white, rgb(0, .8f), 3 }, Align::Right);
    hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 78);
}

// ---- settings

void App::drawSettings() {
    const Theme &c = th();
    backdrop(.55f); top();
    const float w = 1040, rowH = 88, x = (W - w) / 2, h = 6 * rowH + 48, y = 226;
    ui.text(t(tr::settings), x + 4, 142, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.4f), 22 * c.round, 1.8f);
    const struct { uint32_t icon; const Text *name; std::string value; } rows[6] = { { icon::sparkles, &tr::theme, th().title }, { icon::home, &tr::language, kLanguageNames[set.language] }, { set.music ? icon::music : icon::music_off, &tr::music, t(set.music ? tr::on : tr::off) },
        { icon::volume, &tr::volume, "" }, { icon::waves, &tr::moving, t(set.moving ? tr::on : tr::off) }, { icon::power, &tr::quit, "" } };
    for (int i = 0; i < 6; ++i) {
        const float ry = y + 24 + float(i) * rowH; const bool on = setting_ == i;
        if (on) { ui.fill(x + 16, ry + 5, w - 32, rowH - 10, c.accent.alpha(.20f), 14 * c.round); ui.line(x + 16, ry + 5, w - 32, rowH - 10, c.accent, 14 * c.round, 2.4f); }
        ui.icon(rows[i].icon, x + 44, ry + 27, 34, on ? c.accent2 : c.label); ui.fit(t(*rows[i].name), x + 102, ry + 28, 480, { on ? c.strong : c.body, 25, c.text });
        const float vx = x + w - 230;
        if (i == 3) { for (int k = 0; k < 10; ++k) ui.fill(vx - 124 + float(k) * 26, ry + 31, 20, 26, k < set.volume ? mix(c.g0, c.g1, float(k) / 9) : c.text.alpha(.13f), 5 * c.round); }
        else if (i < 5) { ui.fit(rows[i].value, vx, ry + 28, 260, { c.strong, 25, on ? c.heading : c.label }, Align::Center); if (on) { ui.text("‹", vx - 168, ry + 24, { Bold, 32, c.accent2 }); ui.text("›", vx + 156, ry + 24, { Bold, 32, c.accent2 }); } }
    }
    ui.text("VeyAmux " VEYAMUX_VERSION " · GPL-3.0 · Nexus 3: 8BiTw0LF · MihawkGen, PS5 Vulkan: Mihawk · Mesa RADV", W / 2, y + h + 30, { c.body, 18, c.label, c.bg.alpha(.8f), 2 }, Align::Center);
    hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 78);
}

void App::draw() {
    ui.begin();
    switch (page) { case Page::Start: drawStart(); break; case Page::GameList: drawGames(); break; case Page::Demo: drawDemo(); break; case Page::Settings: drawSettings(); break; }
    if (leaving_ > 0) ui.fill(0, 0, W, H, rgb(0, std::clamp(leaving_ * .8f, 0.f, .6f)));
}

}  // namespace vey
