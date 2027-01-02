#include "app.h"
#include "../installer/progress.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <utility>

#include <sys/stat.h>

#include "../ps5/src/platform.h"
#include "pacing.h"
#include "ui_icons.h"

namespace vey {

namespace {
constexpr float K = 1.2f;                              // VeyAmux's measures on a 1080 line screen
constexpr float W = 1920, H = 1080;
constexpr uint32_t kDirections = PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN;
struct Entry { uint32_t icon; const Text *title, *sub; };
constexpr int kEntryCount = 4;
const Entry kEntries[kEntryCount] = { { icon::gamepad, &tr::games, &tr::gamesSub }, { icon::sys_pad8, &tr::retro, &tr::retroSub }, { icon::display, &tr::remote, &tr::remoteSub }, { icon::tv, &tr::stream, &tr::streamSub } };
constexpr int kColumns = 6, kCards = 5;
enum SetRow { SetTheme, SetLanguage, SetMusic, SetVolume, SetMoving, SetHdr, SetShine, SetWhite, SetSpeakers, SetAchievements, SetTry, SetFps, SetNexhen, SetTests, SetUpdate, SetQuit, SetRows };
uint32_t systemIcon(const std::string &i) {
    return i == "gb" || i == "gbc" || i == "gba" || i == "gamegear" || i == "ngp" || i == "wonderswan" || i == "atarilynx" || i == "pokemini" ? icon::sys_handheld : i == "nds" ? icon::sys_dual : i == "arcade" ? icon::sys_cabinet : i == "vb" ? icon::sys_visor : i == "snes" ? icon::sys_pad16
        : i == "megadrive" || i == "32x" ? icon::sys_pad6 : i == "saturn" || i == "psx" || i == "megacd" || i == "pcenginecd" || i == "neogeocd" || i == "3do" ? icon::sys_disc : i == "atari2600" || i == "atari5200" || i == "atari7800" || i == "coleco" || i == "vectrex" ? icon::sys_stick
        : i == "c64" || i == "amiga" || i == "zxspectrum" || i == "amstradcpc" || i == "msx" || i == "dos" || i == "atari800" ? icon::sys_floppy : i == "nes" || i == "mastersystem" ? icon::sys_pad8 : icon::sys_cart;
}
}

void App::load() {
    std::ifstream f(settingsPath);
    for (std::string key; f >> key;) {
        int v = 0;
        if (key == "core") { std::string a, b; f >> a >> b; set.core[a] = b; continue; }
        if (key == "server") { f >> set.server; continue; }
        if (key == "host") { f >> set.host; continue; }
        if (key == "frames") { std::string id; f >> id; if (id.size() == 9) set.ways[id] = 1; continue; }
        if (key == "large") { std::string id; int frames = 0; f >> id >> frames; if (id.size() == 9) set.ways[id] = frames ? WayBoth : WayLarge; continue; }
        if (key == "lossless") { std::string id; f >> id; if (id.size() == 9) set.ways[id] = 1; continue; }
        if (key == "pad") { std::string id; buttons::Map m; f >> id; for (uint8_t &b : m) { int n = 99; f >> n; b = uint8_t(std::clamp(n, 0, 99)); } if (buttons::good(m)) set.pads[id] = m; continue; }
        if (key == "crt") { std::string id; int look = 0; f >> id >> look; if (id.size() == 9 && look > CrtOff && look < CrtLooks) set.ways[id] = 1 + look; continue; }
        if (!(f >> v)) break;
        if (key == "theme") set.theme = std::clamp(v, 0, ThemeCount - 1);
        else if (key == "language") set.language = std::clamp(v, 0, 7);
        else if (key == "volume") set.volume = std::clamp(v, 0, 10);
        else if (key == "music") set.music = v != 0;
        else if (key == "covers") set.covers = v != 0;
        else if (key == "moving") set.moving = v != 0;
        else if (key == "fps") set.fps = v != 0;
        else if (key == "hdr") set.hdr = std::clamp(v, 0, 2);
        else if (key == "white") set.white = std::clamp(v, 100, 400);
        else if (key == "shine") set.shine = v != 0;
        else if (key == "tv") set.crt = std::clamp(int(v), 0, int(CrtLooks) - 1);
        else if (key == "rewind") set.rewind = v != 0;
        else if (key == "nexhen") set.nexhen = v != 0;
        else if (key == "sgsr") set.sgsr = v != 0;
        else if (key == "smoothGames") set.smoothGames = v != 0;
        else if (key == "liveHeight") set.liveHeight = v == 720 || v == 1440 || v == 2160 ? v : 1080;
        else if (key == "liveRate") set.liveRate = v == 30 || v == 120 ? v : 60;
        else if (key == "liveSpeed") set.liveSpeed = std::clamp(v, 0, 150);
        else if (key == "liveNumbers") set.liveNumbers = v != 0;
        else if (key == "speakers") set.speakers = std::clamp(v, 0, 2);
        else if (key == "tubeHeight") set.tubeHeight = v == 720 || v == 1080 || v == 1440 ? v : 2160;
        else if (key == "twitchOwn") set.twitchOwn = v != 0;
        else if (key == "twitchChat") set.twitchChat = v != 0;
        else if (key == "tubeSkip") set.tubeSkip = std::clamp(v, 0, 2);
        else if (key == "tubeTitles") set.tubeTitles = v != 0;
        else if (key == "tubeShorts") set.tubeShorts = v != 0;
        else if (key == "tubeUnseen") set.tubeUnseen = v != 0;
        else if (key == "smooth") set.smooth = v != 0;
        else if (key == "words") set.words = std::clamp(v, 0, 3);
        else if (key == "tests") { set.tests = v != 0; testsChosen = true; }
    }
}
void App::save() const {
    if (test) return;
    const std::string part = settingsPath + ".new";
    { std::ofstream f(part);
      f << "theme " << set.theme << "\nlanguage " << set.language << "\nvolume " << set.volume << "\nmusic " << int(set.music) << "\ncovers " << int(set.covers) << "\nmoving " << int(set.moving) << "\nfps " << int(set.fps) << "\nhdr " << set.hdr << "\nwhite " << set.white << "\nshine " << int(set.shine) << "\ntv " << set.crt << "\nnexhen " << int(set.nexhen) << "\nrewind " << int(set.rewind) << "\nsgsr " << int(set.sgsr) << "\nsmoothGames " << int(set.smoothGames) << "\nsmooth " << int(set.smooth) << "\nspeakers " << set.speakers << "\nwords " << set.words << "\nliveHeight " << set.liveHeight << "\nliveRate " << set.liveRate << "\nliveSpeed " << set.liveSpeed << "\nliveNumbers " << int(set.liveNumbers) << "\ntwitchOwn " << int(set.twitchOwn) << "\ntwitchChat " << int(set.twitchChat) << "\ntubeHeight " << set.tubeHeight << "\ntubeSkip " << set.tubeSkip << "\ntubeTitles " << int(set.tubeTitles) << "\ntubeShorts " << int(set.tubeShorts) << "\ntubeUnseen " << int(set.tubeUnseen) << "\ntests " << int(set.tests) << "\n";
      for (const auto &c : set.core) f << "core " << c.first << " " << c.second << "\n";
      if (!set.server.empty()) f << "server " << set.server << "\n";
      if (!set.host.empty()) f << "host " << set.host << "\n";
      for (const auto &[id, m] : set.pads) if (m != buttons::usual()) { f << "pad " << id; for (const uint8_t b : m) f << " " << int(b); f << "\n"; }
      for (const auto &[id, way] : set.ways) if (way == 1) f << "frames " << id << "\n"; else if (way >= WayBoth) f << "large " << id << " " << int(way == WayBoth) << "\n"; else f << "crt " << id << " " << way - 1 << "\n";
      if (!f.flush()) return; }
    chmod(part.c_str(), 0666);                         // (the console's FTP server is another process)
    std::rename(part.c_str(), settingsPath.c_str());
}

void App::go(Page p) {
    if (p == Page::GameList || p == Page::Remote || p == Page::Stream) { games.refresh(); picked_ = 0; scroll_ = 0; chosen_ = {}; about_ = false; list_.clear(); services_.clear(); }
    if (p == Page::RetroList) { library.scan(); covered_ = 0; if (page == Page::Start) side_ = 0; }
    if (p == Page::Settings) { setting_ = 0; raOpen_ = false; hdrStep_ = 0; }
    if (p == Page::Start) { recentAt_ = 0; if (page == Page::GameList || servicePage()) chosen_ = {}; }
    asked_ = {};
    page = p; changed = true; glowTime_ = 0;
}
void App::startDemo() {
    demo.rate = 60; demo.wanted = 120; if (refresh < 100) { demo.rate = 30; demo.wanted = 60; }
    demo.compare = true; demo.slow = false; demo.look = 0; demo.restart = true; demo.ms = 0; option_ = 0;
    go(Page::Demo);
}
void App::theme(int step) { set.theme = (set.theme + step + ThemeCount) % ThemeCount; fade_ = 1; backdropStale = true; changed = true; save(); }

void App::input(uint32_t held, uint32_t pressed) {
    // a direction that is held repeats
    const uint32_t direction = held & kDirections;
    if (direction != repeating_) { const uint32_t fresh = direction & ~repeating_; repeating_ = direction; repeat_ = 0.38f; pressed = (pressed & ~kDirections) | (pressed & kDirections) | fresh; }
    else if (direction && repeat_ <= 0) { pressed |= direction; repeat_ = 0.10f; }
    if (leaving_ >= 0) return;                         // (a game is starting)
    for (const uint32_t b : { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_L1, PAD_R1, PAD_TRIANGLE, PAD_SQUARE, PAD_CROSS, PAD_CIRCLE, PAD_OPTIONS, PAD_R3 })
        if (pressed & b) press(b);
}

void App::press(uint32_t b) {
    if (b != PAD_CROSS) glowTime_ = 0;
    if (page == Page::Play || page == Page::Live) return;     // (play() and liveControl() have the controllers)
    const int dx = b == PAD_LEFT ? -1 : b == PAD_RIGHT ? 1 : 0, dy = b == PAD_UP ? -1 : b == PAD_DOWN ? 1 : 0;
    if (typing()) { keysPress(b, dx, dy); return; }
    if (b == PAD_TRIANGLE && page != Page::Demo && page != Page::Film) { set.music = !set.music; changed = true; save(); return; }
    if ((b == PAD_L1 || b == PAD_R1) && page != Page::Demo && page != Page::Film) { theme(b == PAD_L1 ? -1 : 1); return; }
    switch (page) {
    case Page::Start: {
        if (!asked_.id.empty()) {                      // what the game starts with
            if (b == PAD_CIRCLE) asked_ = {};
            else if (dx) nextAsked(dx);
            else if (b == PAD_CROSS) startRecent(std::exchange(asked_, {}));
            break;
        }
        const bool terminal = set.theme == Code;       // its entries lie below each other
        if (row_ == 0 && terminal) {
            if (dy) { col_ += dy; if (col_ >= kEntryCount) { row_ = recents_.empty() ? 0 : 1; col_ = recents_.empty() ? kEntryCount - 1 : 0; } col_ = std::max(col_, 0); }
        } else if (dy > 0 && row_ == 0 && !recents_.empty()) { row_ = 1; col_ = std::min(col_, int(recents_.size()) - 1); }
        else if (dy < 0 && row_ == 1) { row_ = 0; col_ = terminal ? kEntryCount - 1 : std::min(col_, kEntryCount - 1); }
        if (dx && !(row_ == 0 && terminal)) col_ = std::clamp(col_ + dx, 0, row_ == 1 ? int(recents_.size()) - 1 : kEntryCount - 1);
        if (b == PAD_CROSS) { if (row_ == 1) { const Played &p = recents_[size_t(col_)]; if (p.kind <= Played::Pc) asked_ = p; else startRecent(p); } else if (col_ == 0) go(Page::GameList); else if (col_ == 1) go(Page::RetroList); else go(col_ == 2 ? Page::Remote : Page::Stream); }
        if (b == PAD_OPTIONS) go(Page::Settings);
        break; }
    case Page::GameList: {
        const int n = int(list_.size());
        if (!chosen_.id.empty()) {                     // what this game starts with
            if (b == PAD_CIRCLE) chosen_ = {};
            else if (dx) nextWay(chosen_, dx);
            else if (b == PAD_CROSS) { games.start(chosen_.id, way(chosen_), set.fps); starting_ = { Played::Console, chosen_.id, "", chosen_.name, "", 0 }; leaving_ = 0; }
            break;
        }
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        if (b == PAD_SQUARE || (b == PAD_CROSS && n == 0)) { games.refresh(); break; }
        if (n == 0) break;
        if (dx) picked_ = std::clamp(picked_ + dx, 0, n - 1);
        if (dy > 0) picked_ = picked_ / kColumns < (n - 1) / kColumns ? std::min(picked_ + kColumns, n - 1) : picked_;
        if (dy < 0 && picked_ >= kColumns) picked_ -= kColumns;
        if (b == PAD_CROSS) chosen_ = list_[size_t(picked_)];
        break; }
    case Page::Remote: case Page::Stream: {
        const int n = int(services_.size());
        if (about_) { if (b == PAD_CIRCLE || b == PAD_CROSS) about_ = false; break; }
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        if (b == PAD_SQUARE || (b == PAD_CROSS && n == 0)) { games.refresh(); break; }
        if (n == 0) break;
        if (dx) picked_ = std::clamp(picked_ + dx, 0, n - 1);
        if (dy > 0 && picked_ / kCards < (n - 1) / kCards) picked_ = std::min(picked_ + kCards, n - 1);
        if (dy < 0 && picked_ >= kCards) picked_ -= kCards;
        if (b == PAD_CROSS) { const ServiceEntry &s = services_[size_t(picked_)]; if (s.name == "Moonlight" && s.own()) openMoon(); else if ((s.name == "YouTube" || s.name == "Twitch") && s.own()) openTube(s.name == "Twitch"); else if (s.own()) openMedia(s.name == "Plex" ? MediaLibrary::Kind::Plex : s.name == "Files" ? MediaLibrary::Kind::Files : MediaLibrary::Kind::Jellyfin); else if (s.id.empty()) about_ = true; else { games.start(s.id, false); starting_ = {}; leaving_ = 0; } }
        break; }
    case Page::Play: case Page::Live: break;
    case Page::Moon: moonPress(b, dx, dy); break;
    case Page::Media: mediaPress(b, dx, dy); break;
    case Page::Film: filmPress(b, dx, dy); break;
    case Page::Tube: tubePress(b, dx, dy); break;
    case Page::RetroList: {
        if (b == PAD_CIRCLE) { if (side_ == 1) side_ = 0; else go(Page::Start); break; }
        if (systems_.empty()) break;
        const RetroSystem &s = systems_[size_t(system_)]; const int n = int(s.games.size());
        if (side_ == 0) {
            if (dy) { system_ = std::clamp(system_ + dy, 0, int(systems_.size()) - 1); systemId_ = systems_[size_t(system_)].id; file_ = 0; fileScroll_ = 0; }
            if ((dx > 0 || b == PAD_CROSS) && n && s.biosFound && !s.cores.empty()) side_ = 1;
            else if (b == PAD_CROSS) { library.scan(); covered_ = 0; }
        } else {
            if (dy) file_ = std::clamp(file_ + dy, 0, std::max(0, n - 1));
            if (dx > 0) file_ = std::min(file_ + 10, std::max(0, n - 1));
            if (dx < 0) side_ = 0;
            if (b == PAD_CROSS && n) { fromStart_ = false; startRetro(); }
        }
        if (b == PAD_OPTIONS) { set.covers = true; save(); covered_ = library.covers(true) ? 1 : 2; }       // (from now on new games get theirs by themselves)
        if (b == PAD_SQUARE && s.cores.size() > 1) {   // the next core that plays this system
            const std::string now = corePath(s); const size_t i = size_t(std::find(s.cores.begin(), s.cores.end(), now) - s.cores.begin());
            set.core[s.id] = RetroPlayer::stem(s.cores[(i + 1) % s.cores.size()]); save();
        }
        break; }
    case Page::Demo: {
        if (b == PAD_CIRCLE) { go(Page::Settings); setting_ = SetTry; break; }
        if (demo.built < 100) break;
        option_ = std::clamp(option_ + dx, 0, 4);
        const int step = b == PAD_CROSS || dy < 0 ? 1 : dy > 0 ? -1 : 0;
        if (!step) break;
        if (option_ == 0) { static const int rates[3] = { 30, 40, 60 }; const int now = int(std::find(rates, rates + 3, demo.rate) - rates); demo.rate = rates[(now + step + 3) % 3]; demo.restart = true; }
        else if (option_ == 1 && demo.look) { demo.look = 0; demo.restart = true; }                 // (back from the old screens)
        else if (option_ == 1) { const std::vector<int> out = outputRates(demo.rate, int(refresh)); const int n = int(out.size()), now = int(std::find(out.begin(), out.end(), outputRate(demo.wanted, demo.rate, int(refresh))) - out.begin()); demo.wanted = out[size_t((now + step + n) % n)]; }
        else if (option_ == 2) demo.compare = !demo.compare;
        else if (option_ == 3) { demo.slow = !demo.slow; demo.restart = true; }
        else { demo.look = (demo.look + step + CrtLooks) % CrtLooks; demo.restart = true; }
        break; }
    case Page::Settings:
        if (raOpen_) { raPress(b); break; }
        if (hdrStep_) { if (b == PAD_CIRCLE || (b == PAD_CROSS && hdrStep_ > 1)) hdrStep_ = 0; else if (b == PAD_CROSS) hdrStep_ = openHdr() ? 2 : 3; break; }
        if (b == PAD_CROSS && setting_ == SetHdr && hdrClosed) { hdrStep_ = 1; break; }
        if (b == PAD_CIRCLE) { go(Page::Start); break; }
        setting_ = std::clamp(setting_ + dy, 0, SetRows - 1);
        if (b == PAD_CROSS && setting_ == SetQuit) { quit = true; break; }
        if (b == PAD_CROSS && setting_ == SetUpdate) { updater.start(set.tests); closing_ = 0; go(Page::Update); break; }
        if (b == PAD_CROSS && setting_ == SetTry) { startDemo(); break; }
        if (b == PAD_CROSS && setting_ == SetAchievements) { raOpen_ = true; break; }
        if (const int step = dx ? dx : b == PAD_CROSS ? 1 : 0) {
            if (setting_ == SetTheme) { theme(step); break; }
            if (setting_ == SetLanguage) set.language = (set.language + step + 8) % 8;
            else if (setting_ == SetMusic) set.music = !set.music;
            else if (setting_ == SetVolume) set.volume = b == PAD_CROSS ? (set.volume + 1) % 11 : std::clamp(set.volume + step, 0, 10);
            else if (setting_ == SetMoving) { set.moving = !set.moving; backdropStale = true; }
            else if (setting_ == SetHdr) set.hdr = (set.hdr + step + 3) % 3;
            else if (setting_ == SetShine) set.shine = !set.shine;
            else if (setting_ == SetWhite) { static constexpr int kWhite[] = { 100, 150, 203, 250, 300, 400 }; int i = 0; while (i < 5 && kWhite[i] < set.white) ++i; set.white = kWhite[(i + step + 6) % 6]; }
            else if (setting_ == SetSpeakers) set.speakers = (set.speakers + step + 3) % 3;
            else if (setting_ == SetFps) set.fps = !set.fps;
            else if (setting_ == SetNexhen) { set.nexhen = !set.nexhen; games.nexhen(set.nexhen); }
            else if (setting_ == SetTests) set.tests = !set.tests;
            else break;
            changed = true; save();
        }
        break;
    case Page::Update:
        if (b == PAD_CIRCLE && !updater.busy()) { go(Page::Settings); setting_ = SetUpdate; }
        if (b == PAD_CROSS && updater.state().stage == VEYU_FAILED) updater.start(set.tests);
        break;
    }
}

void App::update(float dt) {
    time += dt; glowTime_ += dt; repeat_ -= dt;
    fade_ = std::max(0.f, fade_ - dt * 3.f);
    coversWanted.clear();
    if (page == Page::RetroList) {
        if (library.ready() && !library.looking() && libraryAt_ != library.changes()) { libraryAt_ = library.changes(); systems_ = library.list(); }
        if (set.covers && covered_ != 1 && library.covers(covered_ == 2)) covered_ = 1;
        for (int i = 0; i < int(systems_.size()); ++i) if (systems_[size_t(i)].id == systemId_) system_ = i;      // (the order can change when files arrive)
        system_ = std::clamp(system_, 0, std::max(0, int(systems_.size()) - 1));
        const auto glide = [&](float &at, int picked, int count, int rows) { const float t = float(std::clamp(picked - rows / 2, 0, std::max(0, count - rows))); at += (t - at) * (1.f - std::exp(-dt * 16.f)); if (std::fabs(t - at) < .003f) at = t; };
        glide(systemScroll_, system_, int(systems_.size()), 11);
        if (!systems_.empty()) {
            const RetroSystem &s = systems_[size_t(system_)];
            file_ = std::clamp(file_, 0, std::max(0, int(s.games.size()) - 1)); if (s.games.empty() || s.cores.empty() || !s.biosFound) side_ = 0;
            glide(fileScroll_, file_, int(s.games.size()), 11);
            if (!s.games.empty() && !s.games[size_t(file_)].picture.empty()) coversWanted.push_back("file:" + s.games[size_t(file_)].picture);
        }
        return;
    }
    if (page == Page::Play) {
        note_ -= dt; if (menu_ && size_t(slot_) < slots_.size() && !slots_[size_t(slot_)].picture.empty()) coversWanted.push_back("file:" + slots_[size_t(slot_)].picture);
        if (retro.state() == RetroPlayer::State::Running && playPicture && !menu_) tip_ -= dt;
        if (note_ <= 0 && !notes_.empty()) { notes_.pop_front(); if (!notes_.empty()) note_ = notes_.front().top ? 5.f : 2.5f; }
        for (RetroPlayer::Note m = retro.message(); m.text; m = retro.message()) {
            const bool top = m.text == &tr::raUnlocked || m.text == &tr::raAll || m.text == &tr::raSoFar || m.text == &tr::raAgain;
            notes_.push_back({ t(*m.text) + m.extra, top }); if (notes_.size() == 1) note_ = top ? 5.f : 2.5f;
            if (m.text == &tr::saved) slots_ = retro.slots();
            if (m.text == &tr::loaded) { menu_ = false; retro.pause(false); }
        }
        return;
    }
    if (page == Page::Update && updater.state().stage == VEYU_READY) {   // the installer waits for VeyAmux to close, and opens it again
        if ((closing_ += dt) > 3) { save(); quit = true; }
        return;
    }
    if (page == Page::Media || page == Page::Film) { mediaUpdate(dt); return; }
    if (page == Page::Moon) { moonUpdate(dt); return; }
    if (page == Page::Tube) { tubeUpdate(dt); return; }
    if (page == Page::Live) { if (filmPicture && !menu_) tip_ -= dt; return; }
    if (page == Page::Start) { recentUpdate(dt); leaveFor(dt); return; }
    if (page != Page::GameList && !servicePage()) return;
    state_ = games.state(); const std::vector<Game> installed = games.list();
    if (servicePage()) services_ = findServices(installed, page == Page::Stream);
    else { list_.clear(); std::copy_if(installed.begin(), installed.end(), std::back_inserter(list_), [](const Game &g) { return !isService(g); }); }
    const int count = servicePage() ? int(services_.size()) : int(list_.size()), columns = servicePage() ? kCards : kColumns;
    picked_ = std::clamp(picked_, 0, std::max(0, count - 1));
    const float target = float(std::max(0, std::min(picked_ / columns, (count + columns - 1) / columns - 2)));
    scroll_ += (target - scroll_) * (1.f - std::exp(-dt * 14.f));
    if (std::fabs(target - scroll_) < 0.002f) scroll_ = target;
    const int from = std::max(0, int(scroll_) - 1) * columns;
    for (int i = from; i < std::min(count, from + 5 * columns); ++i) {
        if (servicePage()) { if (services_[size_t(i)].picture) coversWanted.push_back(services_[size_t(i)].id); }
        else if (list_[size_t(i)].icon) coversWanted.push_back(list_[size_t(i)].id);
    }
    leaveFor(dt);
}

void App::leaveFor(float dt) {                         // the helper starts the game when VeyAmux is gone
    if (leaving_ < 0) return;
    leaving_ += dt; const Games::Launch l = games.launch();
    if (l == Games::Launch::Accepted && leaving_ > 0.6f && !quit) { recent.add(starting_); quit = true; }
    if (l == Games::Launch::Refused && leaving_ > 3.f) { leaving_ = -1; chosen_ = {}; }
}

// ---- the games that were played last

void App::begin() { recent.open(dataFolder + "/recent.txt"); games.nexhen(set.nexhen); games.refresh(); library.scan(); }
void App::recentUpdate(float dt) {
    if ((recentAt_ -= dt) <= 0) { recentAt_ = 1; recents_ = recent.newest(games.list(), games.state() == Games::State::Ready); if (row_ == 1) { if (recents_.empty()) row_ = 0; else col_ = std::min(col_, int(recents_.size()) - 1); } }
    for (const Played &p : recents_) if (p.kind == Played::Console) coversWanted.push_back(p.id); else if (!p.picture.empty()) coversWanted.push_back("file:" + p.picture);
    if (retroWanted_.id.empty() || !library.ready() || library.looking()) return;
    const Played p = std::exchange(retroWanted_, {}); systems_ = library.list(); libraryAt_ = library.changes();
    for (int i = 0; i < int(systems_.size()); ++i) if (systems_[size_t(i)].id == p.place) {
        const RetroSystem &s = systems_[size_t(i)]; system_ = i; systemId_ = s.id; side_ = 0; file_ = 0;
        for (int k = 0; k < int(s.games.size()); ++k) if (s.games[size_t(k)].path == p.id) { file_ = k; if (!s.cores.empty() && s.biosFound) { fromStart_ = true; startRetro(); return; } }
        go(Page::RetroList); return;                   // (that page says what it lacks)
    }
}
int App::askedWay() const {
    if (asked_.kind == Played::Console) return way({ asked_.id, asked_.name });
    if (asked_.kind == Played::Pc) return set.smooth;
    const bool smooth = set.smoothGames && refresh > 100; return set.crt ? 1 + set.crt : smooth && set.sgsr ? int(WayBoth) : set.sgsr ? int(WayLarge) : smooth;
}
void App::nextAsked(int by) {
    if (asked_.kind == Played::Console) { nextWay({ asked_.id, asked_.name }, by); return; }
    if (asked_.kind == Played::Pc) { set.smooth = !set.smooth; save(); return; }
    const int to = wayAfter(askedWay(), by, [&](int w) { return refresh > 100 || (w != 1 && w != WayBoth); });
    set.crt = to > 1 && to < WayBoth ? to - 1 : 0; set.sgsr = to == WayBoth || to == WayLarge; if (refresh > 100 || set.crt) set.smoothGames = to == 1 || to == WayBoth; save();
}
void App::startRecent(const Played &p) {
    if (p.kind == Played::Console) { const std::vector<Game> all = games.list(); const auto g = std::find_if(all.begin(), all.end(), [&](const Game &x) { return x.id == p.id; }); games.start(p.id, g != all.end() ? way(*g) : 0, set.fps); starting_ = p; starting_.when = 0; leaving_ = 0; }
    else if (p.kind == Played::Retro) { if (!library.looking()) library.scan(); retroWanted_ = p; }
    else if (p.kind == Played::Pc) {
        moon.live = &live; moon.open(dataFolder + "/moonlight");
        if (moon.again(p.place, std::atoi(p.id.c_str()), { set.liveHeight, set.liveRate, set.liveSpeed }, set.speakers != 0)) { fromStart_ = true; beginLive(p); } else openMoon();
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
    if (glyph[0] == '+') {                             // up and down on the direction buttons
        ui.fill(x + size * .36f, y, size * .28f, size, c.text, size * .08f); ui.fill(x, y + size * .36f, size, size * .28f, c.text.alpha(.45f), size * .08f); return;
    }
    const float w = wide ? size * 1.5f : size;
    ui.fill(x, y, w, size, rgb(0x101014, .75f), wide ? size * .3f : size / 2);
    ui.line(x, y, w, size, c.text.alpha(.55f), wide ? size * .3f : size / 2, 1.6f);
    if (wide) { ui.text(glyph, x + w / 2, y + size / 2 - size * .3375f, { Bold, size * .54f, c.text }, Align::Center); return; }
    // the four symbols are pictures around the button's middle: a font's lie on its baseline, each at a height of its own
    const std::string g = glyph; const float s = size * .74f;
    ui.icon(g == "×" ? icon::button_cross : g == "○" ? icon::button_circle : g == "□" ? icon::button_square : g == "≡" ? icon::button_options : icon::button_triangle, x + (size - s) / 2, y + (size - s) / 2, s, c.text);
}

void App::hints(const std::vector<Hint> &list, float y) {
    const Theme &c = th();
    const Ui::Style s{ c.body, 19, c.text }; const auto wide = [](const Hint &h) { return h.button[1] == '1' || h.button[1] == '3'; };      // L1, R3
    float w = 0;
    for (const Hint &h : list) w += (wide(h) ? 42.f : 28.f) + (h.text[0] ? 10 + ui.width(h.text, s) + 34 : 8);
    float x = (W - w + 34) / 2;
    for (const Hint &h : list) {
        button(h.button, x, y, 28);
        x += wide(h) ? 42 : 28;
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

float App::tilesHeight() const { return (set.theme == Vice ? 196.f : set.theme == Code ? 34.f + 58 + kEntryCount * 54 + 10 : set.theme == Inferno ? 268.f : 238.f) * K; }

void App::tiles(float y) {
    const Theme &c = th();
    const auto lit = [&](int i) { return row_ == 0 && col_ == i; };
    if (set.theme == Vice) {                           // neon signs of dark glass, each in its own colour
        static const Color neon[kEntryCount] = { rgb(0xff4f9a), rgb(0xb07cff), rgb(0x3fe0d0), rgb(0xffa94d) };
        const float w = 300 * K, h = 196 * K, gap = 24 * K, r = 18 * K; float x = (W - kEntryCount * w - (kEntryCount - 1) * gap) / 2;
        for (int i = 0; i < kEntryCount; ++i, x += w + gap) {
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
        for (int i = 0; i < kEntryCount; ++i) {
            const float ry = y + (34 + 58 + float(i) * 54) * K, rh = 54 * K; const bool on = lit(i); const Color ink = on ? c.accentInk : c.heading;
            if (on) ui.fill(x + 2, ry, w - 4, rh, c.accent); else if (i % 2 == 0) ui.fill(x + 2, ry, w - 4, rh, c.accent.alpha(.07f));
            ui.text("[" + std::to_string(i + 1) + "]", x + 26, ry + 18, { MonoBold, 22, on ? c.accentInk : c.accent2 }); ui.icon(kEntries[i].icon, x + 88, ry + 17, 31, on ? c.accentInk : c.accent);
            ui.fit(t(*kEntries[i].title), x + 138, ry + 18, 340, { MonoBold, 22, ink }); ui.fit(t(*kEntries[i].sub), x + 500, ry + 20, w - 530, { Mono, 18, on ? c.accentInk : c.label });
        }
    } else if (set.theme == Inferno) {                 // banners that glow from below
        const float w = 268 * K, h = 268 * K, gap = 30 * K; float x = (W - kEntryCount * w - (kEntryCount - 1) * gap) / 2;
        for (int i = 0; i < kEntryCount; ++i, x += w + gap) {
            const bool on = lit(i);
            if (on) ui.glow(x, y, w, h, c.accent2.alpha(.45f + .08f * std::sin(glowTime_ * 3.f)), 0, 26, 4);
            ui.shape(FillDown, x, y, w, h * .55f, rgb(0x0d0504, .95f), rgb(0x1a0806, .95f)); ui.shape(FillDown, x, y + h * .55f, w, h * .45f, rgb(0x1a0806, .95f), on ? rgb(0xa3260c, .95f) : rgb(0x4a120a, .95f));
            ui.line(x, y, w, h, on ? c.accent2 : rgb(0x5a2016), 0, on ? 2.4f : 1.4f); ui.fill(x - 8, y - 5, w + 16, 6, on ? c.accent2 : rgb(0x8a3a1c)); ui.line(x + 9, y + 9, w - 18, h - 18, rgb(0xffb08a, .2f), 0, 1.2f);
            ui.icon(kEntries[i].icon, x + w / 2 - 39, y + 42, 78, on ? rgb(0xffd9a0) : rgb(0xff9a4a)); ui.fit(t(*kEntries[i].title), x + w / 2, y + 144, w - 40, { Capitals, 28, c.heading }, Align::Center);
            ui.fill(x + w / 2 - 32, y + 194, 64, 2.4f, c.accent2); ui.wrap(t(*kEntries[i].sub), x + w / 2, y + 212, w - 48, { Body, 19, rgb(0xf0d3c3) }, Align::Center, 3);
        }
    } else {                                           // cartridges
        const float w = 276 * K, h = 238 * K, gap = 34 * K; float x = (W - kEntryCount * w - (kEntryCount - 1) * gap) / 2;
        for (int i = 0; i < kEntryCount; ++i, x += w + gap) {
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

static std::string playedOn(const Played &p) {
    if (p.kind == Played::Retro) { for (const System &q : systems()) if (p.place == q.id) return q.name; return ""; }
    return p.kind == Played::Console ? veyd_ps4(p.id.c_str()) ? "PS4" : "PS5" : p.kind == Played::Pc ? "Moonlight" : p.kind == Played::Xbox ? "Xbox Cloud" : "GeForce NOW";
}

void App::drawStart() {
    const Theme &c = th();
    backdrop(); top();
    const Color edge = set.theme == Retro ? Color{ 0, 0, 0, 0 } : c.bg.alpha(.85f);
    const bool headline = set.theme != Code;
    constexpr float size = 176, space = 30, row = 5 * size + 4 * space, block = 42 + size + 62;
    const float all = (headline ? 92.f : 0.f) + tilesHeight() + 40 + block;
    float y = std::max(110.f, (H - 150 - all) / 2 + 30);
    if (headline) { ui.fit(t(tr::headline), W / 2, y, 1500, { c.head, 50 * c.headScale, c.backHeading, edge, 4, c.headCaps }, Align::Center); y += 92; }
    tiles(y); y += tilesHeight() + 40;
    const Color ink = set.theme == Retro ? c.backHeading : c.text, faint = set.theme == Retro ? c.backText : c.label;
    if (set.theme != Retro) ui.fill(W / 2 - row / 2 - 34, y - 16, row + 68, block + 22, c.bg.alpha(.58f), 18 * c.round);
    std::string why; const bool failed = leaving_ >= 0 && games.launch(&why) == Games::Launch::Refused;
    ui.fit(leaving_ < 0 ? std::string(t(tr::recentTitle)) : failed ? std::string(t(tr::refused)) + (why.empty() ? "" : " (" + why + ")") : std::string(t(tr::starting)) + "  " + starting_.name, W / 2, y - 2, 1400, { c.strong, 23, failed ? c.accent2 : ink, edge, 3 }, Align::Center); y += 42;
    if (recents_.empty()) ui.wrap(t(tr::recentNone), W / 2, y + size / 2 - 14, row, { c.body, 21, faint, edge, 3 }, Align::Center, 2);
    float x = W / 2 - (float(recents_.size()) * (size + space) - space) / 2; const float r = 16 * c.round;
    for (size_t i = 0; i < recents_.size(); ++i, x += size + space) {
        const Played &p = recents_[i]; const bool on = row_ == 1 && col_ == int(i); const float grow = on ? 7 + 1.5f * std::sin(glowTime_ * 3.f) : 0, px = x - grow, py = y - grow, ps = size + 2 * grow;
        if (on) ui.glow(px, py, ps, ps, c.accent.alpha(.8f), r, 20, 5);
        ui.fill(px, py, ps, ps, c.surface, r); const auto l = coverLayer.find(p.kind == Played::Console ? p.id : "file:" + p.picture);
        if (l != coverLayer.end()) ui.picture(Cover, px, py, ps, ps, float(l->second), rgb(0xffffff), r); else ui.icon(p.kind == Played::Console ? icon::gamepad : p.kind == Played::Retro ? systemIcon(p.place) : p.kind == Played::Pc ? icon::svc_moonlight : p.kind == Played::Xbox ? icon::svc_xbox : icon::svc_gfn, x + size / 2 - 38, y + size / 2 - 38, 76, on ? c.accent2 : c.dim);
        ui.line(px, py, ps, ps, on ? c.accent : c.border, r, on ? 4 : 1.5f);
        const std::string from = playedOn(p);
        const Ui::Style name{ on ? c.strong : c.body, 18, ink, edge, 2 }, kind{ c.body, 15, faint, edge, 2 }; ui.text(cut(p.name, name, size + 16), x + size / 2, y + size + 12, name, Align::Center); ui.text(cut(from, kind, size + 16), x + size / 2, y + size + 36, kind, Align::Center);
    }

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
    if (!asked_.id.empty()) { drawChoice(asked_, askedWay()); return; }
    hints({ { "×", t(tr::choose) }, { "△", (std::string(t(tr::musicHint)) + ": " + t(set.music ? tr::on : tr::off)).c_str() }, { "≡", t(tr::settings) } }, dy + 70);
}

// ---- the installed games

void App::drawEmpty() {                                // nothing to list: why, and what to do about it
    const Theme &c = th(); const bool none = state_ == Games::State::NoHelper;
    const float w = 940, x = (W - w) / 2, text = none ? ui.wrap(t(tr::noHelperSub), 0, 0, w - 120, { c.body, 24 }, Align::Center, 0, true) : 0, h = 220 + text + (state_ == Games::State::Looking ? 0.f : 80.f), y = (H - h) / 2;
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
    ui.icon(none ? icon::sys_console : page == Page::Remote ? icon::display : page == Page::Stream ? icon::tv : icon::gamepad, W / 2 - 40, y + 36, 80, c.accent2);
    ui.fit(t(none ? tr::noHelper : state_ == Games::State::Looking ? servicePage() ? tr::lookingApps : tr::looking : tr::noGames), W / 2, y + 136, w - 80, { c.strong, 32, c.heading }, Align::Center);
    if (none) ui.wrap(t(tr::noHelperSub), W / 2, y + 194, w - 120, { c.body, 24, c.text }, Align::Center);
    if (state_ != Games::State::Looking) primary(W / 2 - 150, y + h - 86, 300, 56, t(tr::again), true);
    hints({ { "×", t(tr::again) }, { "○", t(tr::back) } }, H - 62);
}

// ---- Remote Play and streaming: the console's apps for them

void App::drawServices() {
    const Theme &c = th(); const Text &title = page == Page::Stream ? tr::stream : tr::remote;
    backdrop(.62f); top();
    ui.text(t(title), 96, 108, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    if (services_.empty()) { drawEmpty(); return; }
    const float w = 316, h = 300, gap = 28, r = 20 * c.round, pic = 176, rowH = h + gap; const int n = int(services_.size()), wide = std::min(n, kCards);
    const float left = (W - float(wide) * w - float(wide - 1) * gap) / 2, first = n <= kCards ? 330 : 196;
    for (int i = 0; i < n; ++i) {
        const ServiceEntry &s = services_[size_t(i)]; const float x = left + float(i % kCards) * (w + gap), y = first + (float(i / kCards) - scroll_) * rowH;
        if (y < 0 || y > 860) continue;
        const float a = std::clamp(std::min((y - 60) / 100, (900 - y) / 100), 0.f, 1.f); const bool on = i == picked_, here = !s.id.empty() || s.own();
        if (on) ui.glow(x, y, w, h, c.accent.alpha((.6f + .1f * std::sin(glowTime_ * 3.f)) * a), r, 22, 5);
        ui.fill(x, y, w, h, c.surfaceDeep.alpha((here ? .95f : .78f) * a), r); if (here) ui.fill(x, y, w, h, c.accent.alpha((on ? .16f : .06f) * a), r);
        ui.line(x, y, w, h, on ? c.accent.alpha(a) : c.border.alpha(a), r, on ? 4 : 1.5f);
        const float px = x + (w - pic) / 2, py = y + 22; const auto l = here ? coverLayer.find(s.id) : coverLayer.end();
        if (l != coverLayer.end()) ui.picture(Cover, px, py, pic, pic, float(l->second), rgb(0xffffff, a), 16 * c.round);
        else ui.icon(s.icon, x + w / 2 - 52, py + 36, 104, (here ? c.accent2 : c.dim).alpha(a));
        ui.fit(s.name == "Files" ? t(tr::ownFilms) : s.name, x + w / 2, y + 212, w - 32, { c.strong, 24, (here ? c.heading : c.label).alpha(a) }, Align::Center);
        ui.fit(t(here ? tr::open : tr::notInstalled), x + w / 2, y + 252, w - 32, { c.body, 19, (here ? c.accent2 : c.dim).alpha(a) }, Align::Center);
    }
    const ServiceEntry &s = services_[size_t(picked_)];
    if (leaving_ >= 0) {
        std::string why; const bool failed = games.launch(&why) == Games::Launch::Refused;
        ui.shape(FillDown, 0, H - 210, W, 210, c.bg.alpha(0), c.bg.alpha(.95f));
        ui.fit(failed ? std::string(t(tr::appRefused)) + (why.empty() ? "" : " (" + why + ")") : t(tr::starting) + std::string("  ") + s.name, W / 2, H - 122, 1500, { c.strong, 32, failed ? c.accent2 : c.heading }, Align::Center);
        return;
    }
    if (about_) {
        const bool store = s.from.empty(); const float pw = 900, ph = store ? 330 : 390, x = (W - pw) / 2, y = (H - ph) / 2 - 20;
        ui.fill(0, 0, W, H, rgb(0, .62f)); ui.fill(x, y, pw, ph, c.surfaceDeep.alpha(.98f), 22 * c.round); ui.line(x, y, pw, ph, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f);
        ui.icon(s.icon, W / 2 - 36, y + 34, 72, c.accent2); ui.fit(s.name, W / 2, y + 124, pw - 80, { c.strong, 34, c.heading }, Align::Center);
        ui.fit(t(store ? tr::fromStore : tr::fromWeb), W / 2, y + 180, pw - 80, { c.body, 24, c.text }, Align::Center);
        if (!store) ui.fit(s.from, W / 2, y + 226, pw - 80, { Mono, 23, c.accent2 }, Align::Center);
        primary(W / 2 - 150, y + ph - 86, 300, 56, t(tr::back), true); hints({ { "×", t(tr::back) } }, H - 58);
        return;
    }
    hints({ { "×", t(s.id.empty() && !s.own() ? tr::choose : tr::open) }, { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58);
}

void App::drawGames() {
    const Theme &c = th();
    backdrop(.62f); top();
    ui.text(t(tr::games), 96, 108, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    if (list_.empty()) { drawEmpty(); return; }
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
    if (!chosen_.id.empty() && leaving_ < 0) { drawChoice({ Played::Console, chosen_.id, "", chosen_.name, "", 0 }, way(chosen_)); return; }
    hints({ { "×", t(tr::choose) }, { "□", t(tr::again) }, { "○", t(tr::back) } }, H - 58);
}

void App::drawChoice(const Played &p, int now) {       // before a game starts: as usual, with frame generation, or as an old screen shows it
    const Theme &c = th(); const bool own = p.kind == Played::Console;
    const char *const about = !own ? t(p.kind == Played::Pc ? tr::forPc : tr::forRetro) : t(now == WayBoth ? tr::bothOn : now == WayLarge ? tr::largeOn : now > 1 ? tr::crtOn : now ? tr::framesOn : tr::framesOff);
    const Ui::Style s{ c.body, 22, c.label };
    float text = 0; for (const Text *each : { &tr::crtOn, &tr::framesOn, &tr::framesOff, &tr::bothOn, &tr::largeOn, &tr::forRetro }) text = std::max(text, ui.wrap(t(*each), 0, 0, 820, s, Align::Center, 0, true));   // (the panel keeps its size)
    const float w = 960, pic = 200, h = 500 + text, x = (W - w) / 2, y = (H - h) / 2 - 20, r = 22 * c.round;
    ui.fill(0, 0, W, H, rgb(0, .62f));
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.98f), r); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), r, 1.8f);
    const float px = x + 48, py = y + 44; ui.fill(px, py, pic, pic, c.surface, 14 * c.round);
    const auto l = coverLayer.find(own ? p.id : "file:" + p.picture);
    if (l != coverLayer.end()) ui.picture(Cover, px, py, pic, pic, float(l->second), rgb(0xffffff), 14 * c.round); else ui.icon(own ? icon::gamepad : p.kind == Played::Pc ? icon::svc_moonlight : systemIcon(p.place), px + pic / 2 - 42, py + pic / 2 - 42, 84, c.dim);
    ui.line(px, py, pic, pic, c.border, 14 * c.round, 1.5f);
    ui.wrap(p.name, px + pic + 36, py + 34, w - pic - 132, { c.strong, 36, c.heading }, Align::Left, 2);
    ui.text(playedOn(p), px + pic + 36, py + pic - 38, { c.strong, 21, c.accent2 });
    const float ry = py + pic + 32;                    // the choice
    ui.fill(x + 48, ry, w - 96, 78, c.accent.alpha(.20f), 14 * c.round); ui.line(x + 48, ry, w - 96, 78, c.accent, 14 * c.round, 2.4f);
    ui.icon(now > 1 && now < WayBoth ? icon::tv : icon::sparkles, x + 72, ry + 22, 34, c.accent2); ui.fit(t(own ? tr::frames : tr::screen), x + 126, ry + 24, 300, { c.strong, 26, c.text });
    const float vx = x + w - 260; ui.fit(now == WayBoth ? std::string(t(tr::framesName)) + " + SGSR 1" : now == WayLarge ? "SGSR 1" : now > 1 ? kCrtNames[now - 1] : now ? t(tr::framesName) : t(tr::off), vx, ry + 24, 300, { c.strong, 26, c.heading }, Align::Center);
    ui.text("‹", vx - 178, ry + 19, { Bold, 34, c.accent2 }); ui.text("›", vx + 166, ry + 19, { Bold, 34, c.accent2 });
    ui.wrap(about, W / 2, ry + 98, 820, s, Align::Center);
    primary(W / 2 - 170, y + h - 86, 340, 58, t(tr::start), true);
    hints({ { "×", t(tr::start) }, { "○", t(tr::back) } }, H - 58);
}

// ---- retro games

std::string App::cut(std::string text, const Ui::Style &s, float width) const {
    if (ui.width(text, s) <= width) return text;
    while (!text.empty() && ui.width(text + "…", s) > width) { while (!text.empty() && (uint8_t(text.back()) & 0xC0) == 0x80) text.pop_back(); if (!text.empty()) text.pop_back(); }
    return text + "…";
}

std::string App::corePath(const RetroSystem &s) const {
    const auto c = set.core.find(s.id);
    if (c != set.core.end()) for (const std::string &p : s.cores) if (RetroPlayer::stem(p) == c->second) return p;
    return s.cores.empty() ? "" : s.cores[0];
}

void App::startRetro() {
    const RetroSystem &s = systems_[size_t(system_)];
    const std::string core = corePath(s), home = library.home();
    if (core.empty()) return;
    const RetroFile f = s.games[size_t(file_)]; recent.add({ Played::Retro, f.path, s.id, f.name, f.picture, 0 });
    RetroGame g; g.core = core; g.rom = f.path; g.title = f.name;
    g.systemDir = home + "/bios"; g.saveDir = home + "/saves/" + s.id; g.stateDir = home + "/states/" + s.id; g.optionsDir = home + "/options"; g.tempDir = home + "/temp"; g.rewind = goesBack(s.id); systemId_ = s.id; slot_ = 0; slots_.clear(); padOpen_ = padAsks_ = goingBack_ = false;
    for (const std::string &d : { g.saveDir, g.stateDir }) { mkdir(d.c_str(), 0777); chmod(d.c_str(), 0777); }
    menu_ = false; tip_ = 5; note_ = 0; touch_ = select_ = 0; touchUsed_ = false; waitRelease_ = true; playPicture = false;
    g.system = s.id; g.raUser = ra.user(); g.raToken = ra.token(); notes_.clear(); netOpen_ = false;
    retro.open(g);
    go(Page::Play);
}
void App::leaveRetro() { retro.close(); menu_ = netOpen_ = padOpen_ = goingBack_ = false; typing_ = Typing::Nothing; playPicture = false; repeat_ = .3f; go(fromStart_ ? Page::Start : Page::RetroList); }

enum { MenuResume, MenuSave, MenuLoad, MenuReset, MenuDisc, MenuNet, MenuPad, MenuBack, MenuScreen, MenuSmooth, MenuLeave };
std::vector<int> App::menuItems() const {
    std::vector<int> m{ MenuResume, MenuSave, MenuLoad, MenuReset };
    if (retro.discs() > 1) m.push_back(MenuDisc);
    m.push_back(MenuNet); m.push_back(MenuPad); if (retro.rewinds()) m.push_back(MenuBack); m.push_back(MenuScreen); if (refresh > 100) m.push_back(MenuSmooth); m.push_back(MenuLeave);
    return m;
}
void App::menuPress(int dx, bool ok) {
    const int item = menuItems()[size_t(menuRow_)];
    const auto resume = [&] { menu_ = false; waitRelease_ = true; retro.pause(false); };
    // (an old screen or frame generation: choosing one turns the other off)
    if (item == MenuScreen && (dx || ok)) { const int n = CrtLooks + 1, was = set.crt ? set.crt + 1 : set.sgsr, now = (was + (dx ? dx : 1) + n) % n; set.sgsr = now == 1; set.crt = now > 1 ? now - 1 : 0; if (set.crt) set.smoothGames = false; save(); }       // sharp, SGSR 1, then the old screens
    if (item == MenuSmooth && (dx || ok)) { set.smoothGames = !set.smoothGames; if (set.smoothGames) set.crt = 0; save(); }
    if (item == MenuBack && (dx || ok)) { set.rewind = !set.rewind; save(); }
    if ((item == MenuSave || item == MenuLoad) && dx) slot_ = (slot_ + dx + RetroPlayer::kSlots) % RetroPlayer::kSlots;
    if (!ok) return;
    if (item == MenuPad) { padOpen_ = true; padAsks_ = false; padRow_ = 0; }
    if (item == MenuResume) resume();
    else if (item == MenuSave) retro.saveState(slot_);
    else if (item == MenuLoad) retro.loadState(slot_);
    else if (item == MenuReset) { retro.reset(); resume(); }
    else if (item == MenuDisc) { retro.nextDisc(); resume(); }
    else if (item == MenuNet) { netOpen_ = true; netRow_ = 0; }
    else if (item == MenuLeave) leaveRetro();
}

// The controllers while a game runs. The touch pad is Select when it is pressed briefly and the menu when it is held; L3 and R3
// together open the menu too. In the menu they steer the menu.
void App::play(const RetroPad *pads, int count, uint32_t raw, float dt) {
    const uint32_t direction = raw & kDirections;
    static uint32_t before = 0; const uint32_t pressed = raw & ~before; before = raw;
    uint32_t fresh = pressed;
    if (direction != repeating_) { repeating_ = direction; repeat_ = .38f; } else if (direction && repeat_ <= 0) { fresh |= direction; repeat_ = .10f; }
    if (retro.state() != RetroPlayer::State::Running) {      // loading, or it did not start
        if (retro.state() == RetroPlayer::State::Failed && (pressed & (PAD_CROSS | PAD_CIRCLE))) leaveRetro();
        return;
    }
    if (menu_ && padOpen_) { padPress(fresh & (PAD_UP | PAD_DOWN | PAD_CROSS | PAD_CIRCLE | PAD_SQUARE), fresh & PAD_UP ? -1 : fresh & PAD_DOWN ? 1 : 0, count ? pads[0].buttons : 0); return; }
    if (menu_ && (typing() || netOpen_)) {              // a button at a time, as on the other pages
        for (const uint32_t b : { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_L1, PAD_R1, PAD_SQUARE, PAD_CROSS, PAD_CIRCLE, PAD_OPTIONS }) if ((fresh & b) && menu_) {
            const int dx = b == PAD_LEFT ? -1 : b == PAD_RIGHT ? 1 : 0, dy = b == PAD_UP ? -1 : b == PAD_DOWN ? 1 : 0;
            if (typing()) keysPress(b, dx, dy); else if (netOpen_) netPress(b, dy);
        }
        return;
    }
    if (menu_) {
        const int n = int(menuItems().size());
        if (fresh & PAD_UP) menuRow_ = (menuRow_ + n - 1) % n;
        if (fresh & PAD_DOWN) menuRow_ = (menuRow_ + 1) % n;
        menuRow_ = std::min(menuRow_, n - 1);
        if (pressed & (PAD_CIRCLE | PAD_TOUCH_PAD | PAD_OPTIONS)) { menu_ = false; waitRelease_ = true; touchUsed_ = true; retro.pause(false); }
        else if (pressed & PAD_CROSS) menuPress(0, true);
        else if (fresh & (PAD_LEFT | PAD_RIGHT)) menuPress(fresh & PAD_LEFT ? -1 : 1, false);
        return;
    }
    bool open = (raw & (PAD_L3 | PAD_R3)) == (PAD_L3 | PAD_R3);
    if (raw & PAD_TOUCH_PAD) { touch_ += dt; if (touch_ > .45f && !touchUsed_) open = true; }
    else { if (touch_ > 0 && !touchUsed_) select_ = .12f; touch_ = 0; touchUsed_ = false; }
    if (open) { menu_ = true; menuRow_ = 0; touchUsed_ = true; touch_ = 0; goingBack_ = false; retro.rewind(false); slots_ = retro.slots(); retro.pause(true); return; }
    RetroPad p[4];
    for (int i = 0; i < std::min(count, 4); ++i) p[i] = pads[i];
    if (waitRelease_) { if (raw & ~uint32_t(PAD_TOUCH_PAD)) p[0] = {}; else waitRelease_ = false; }    // (the press that chose the game is not for the game)
    if (select_ > 0) { select_ -= dt; p[0].buttons |= 1u << 2; }
    // held L2 goes back in time, where the game has no use for it (whatever the buttons are changed to)
    goingBack_ = set.rewind && retro.rewinds() && retro.net() == Netplay::Off && (p[0].buttons >> 12 & 1); retro.keepBack(set.rewind); retro.rewind(goingBack_); if (set.rewind && retro.rewinds()) p[0].buttons &= ~(1u << 12);
    if (const auto m = set.pads.find(systemId_); m != set.pads.end()) for (RetroPad &x : p) x.buttons = buttons::through(m->second, x.buttons);
    retro.pads(p, 4);
}

void App::drawRetro() {
    const Theme &c = th();
    backdrop(.62f); top();
    ui.text(t(tr::retro), 96, 108, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    const float y0 = 190, h = 770, lw = 560, lx = 96, rx = lx + lw + 28, rw = W - 96 - rx, rowH = 66;
    const Color edge = set.theme == Retro ? rgb(0) : c.accent.alpha(.35f);
    for (const auto &b : { std::pair{ lx, lw }, std::pair{ rx, rw } }) { ui.fill(b.first, y0, b.second, h, c.surfaceDeep.alpha(.93f), 22 * c.round); ui.line(b.first, y0, b.second, h, edge, 22 * c.round, 1.6f); }
    if (systems_.empty()) { ui.fit(t(tr::readingFolders), W / 2, y0 + h / 2 - 20, 900, { c.strong, 32, c.heading }, Align::Center); hints({ { "○", t(tr::back) } }, H - 62); return; }
    // rows of a list; those at its edges fade away
    const auto shade = [&](float y) { return std::clamp(std::min((y - (y0 - 26)) / 34, (y0 + h - 40 - y) / 34), 0.f, 1.f); };
    const auto mark = [&](float x, float y, float w, bool on, float a) { if (on) { ui.fill(x, y, w, rowH - 8, c.accent.alpha(.22f * a), 13 * c.round); ui.line(x, y, w, rowH - 8, c.accent.alpha(a), 13 * c.round, 2.4f); } else { ui.fill(x, y, w, rowH - 8, c.accent.alpha(.10f * a), 13 * c.round); } };
    for (int i = std::max(0, int(systemScroll_) - 1); i < std::min(int(systems_.size()), int(systemScroll_) + 13); ++i) {
        const RetroSystem &s = systems_[size_t(i)]; const float y = y0 + 22 + (float(i) - systemScroll_) * rowH, a = shade(y);
        if (a <= 0 || y > y0 + h - rowH) continue;
        const bool on = i == system_, live = !s.games.empty(); const float k = a * (live ? 1.f : .55f);
        if (on) mark(lx + 14, y, lw - 28, side_ == 0, a);
        ui.icon(systemIcon(s.id), lx + 34, y + 13, 32, (on ? c.accent2 : c.label).alpha(k));
        const Ui::Style st{ on ? c.strong : c.body, 24, (live ? c.text : c.label).alpha(k) };
        ui.text(cut(s.name, st, lw - 190), lx + 86, y + 12, st);
        if (live) ui.text(std::to_string(s.games.size()), lx + lw - 40, y + 14, { c.strong, 21, c.accent2.alpha(a) }, Align::Right);
    }
    const RetroSystem &s = systems_[size_t(system_)];
    const std::string home = library.home();
    const std::string corePicked = corePath(s); std::string coreName = RetroPlayer::stem(corePicked); if (const size_t p = coreName.rfind("_libretro"); p != std::string::npos) coreName.resize(p);
    if (s.games.empty() || s.cores.empty() || !s.biosFound) {     // what is missing, and exactly where it goes
        float y = y0 + 54; const float x = rx + 54, w = rw - 108;
        ui.icon(systemIcon(s.id), x, y, 64, c.accent2); ui.text(cut(s.name, { c.strong, 36, c.heading }, w - 90), x + 86, y + 8, { c.strong, 36, c.heading }); y += 108;
        const Ui::Style body{ c.body, 23, c.text }, code{ Mono, 21, c.accent2 }, dim{ c.body, 20, c.label };
        const auto part = [&](uint32_t ic, const char *text, const std::string &names, const std::string &where) {
            ui.icon(ic, x, y + 2, 34, c.label);
            y += ui.wrap(text, x + 52, y, w - 52, body, Align::Left) + 10; y += ui.wrap(names, x + 52, y, w - 52, code, Align::Left, 4) + 8;
            if (!where.empty()) y += ui.wrap(where, x + 52, y, w - 52, dim, Align::Left, 2);
            y += 34; };
        if (s.cores.empty()) { std::string n; for (const std::string &k : s.wantedCores) n += (n.empty() ? "" : "   ") + k + "_libretro.so"; part(icon::system, t(tr::needsCore), n, home + "/cores"); }
        if (!s.biosFound) part(icon::save, t(tr::needsBios), s.bios, home + "/bios");
        if (s.games.empty()) part(icon::folder, t(tr::putGames), s.folder, std::string(t(tr::orUsb)) + " veyamux/games/" + s.id);
        if (!s.optional.empty() && !s.cores.empty()) part(icon::save, t(tr::betterBios), s.optional, home + "/bios");
        hints({ { "×", t(tr::again) }, { "○", t(tr::back) } }, H - 62); return;
    } else {
        const RetroFile &f = s.games[size_t(file_)]; const auto cover = coverLayer.find("file:" + f.picture); const bool pictured = !f.picture.empty() && cover != coverLayer.end();
        const float pw = pictured ? 400.f : 0.f, w = rw - 28 - (pictured ? pw + 40 : 0);
        for (int i = std::max(0, int(fileScroll_) - 1); i < std::min(int(s.games.size()), int(fileScroll_) + 13); ++i) {
            const float y = y0 + 22 + (float(i) - fileScroll_) * rowH, a = shade(y);
            if (a <= 0 || y > y0 + h - rowH) continue;
            const bool on = i == file_ && side_ == 1;
            if (on) mark(rx + 14, y, w, true, a);
            const Ui::Style st{ on ? c.strong : c.body, 24, (on ? c.heading : c.text).alpha(a) };
            ui.text(cut(s.games[size_t(i)].name, st, w - 48), rx + 38, y + 12, st);
        }
        if (pictured) { const float x = rx + rw - pw - 26, y = y0 + 40; ui.picture(Cover, x, y, pw, pw, float(cover->second)); }
    }
    const Library::Fetching get = library.fetching(); const std::string covers = get.busy && get.of ? std::string(t(tr::coversBusy)) + "  " + std::to_string(get.at) + " / " + std::to_string(get.of) : get.over && get.of ? std::string(t(tr::coversDone)) + ": " + std::to_string(get.got) : "";
    if (!covers.empty()) ui.text(covers, W - 96, 132, { c.body, 22, c.label, c.bg.alpha(.8f), 2 }, Align::Right);
    std::vector<Hint> l{ { "×", t(side_ == 1 ? tr::play : tr::choose) } };
    const std::string coreText = std::string(t(tr::core)) + ": " + coreName;
    if (s.cores.size() > 1) l.push_back({ "□", coreText.c_str() });
    if (!get.busy) l.push_back({ "≡", t(tr::coversGet) });
    l.push_back({ "○", t(tr::back) });
    hints(l, H - 62);
}

void App::drawPlay() {
    const Theme &c = th();
    ui.fill(0, 0, W, H, rgb(0));
    const RetroPlayer::State st = retro.state();
    if (st == RetroPlayer::State::Failed) {
        backdrop(.62f); top();
        const std::string e = retro.error(); const bool ended = e == "ended", d3 = e == "3d";
        const float w = 1100, x = (W - w) / 2; const Ui::Style s{ c.body, 24, c.text };
        const std::string why = d3 ? t(tr::core3d) : ended ? "" : e;
        const float th = why.empty() ? 0 : ui.wrap(why, 0, 0, w - 120, s, Align::Center, 6, true), h = 300 + th, y = (H - h) / 2;
        ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, c.accent.alpha(.45f), 22 * c.round, 1.6f);
        ui.icon(icon::sys_cart, W / 2 - 40, y + 36, 80, c.accent2);
        ui.fit(t(ended ? tr::gameEnded : tr::cannotPlay), W / 2, y + 136, w - 80, { c.strong, 32, c.heading }, Align::Center);
        if (!why.empty()) ui.wrap(why, W / 2, y + 194, w - 120, s, Align::Center, 6);
        if (!ended) ui.fit(library.home() + "/veyamux.log", W / 2, y + h - 62, w - 80, { Mono, 18, c.label }, Align::Center);
        hints({ { "×", t(tr::back) } }, H - 62);
        return;
    }
    if (playPicture) {
        float x, y, w, h; playRect(x, y, w, h); ui.picture(PictureB, x, y, w, h, 0);
        if (menu_) ui.fill(0, 0, W, H, rgb(0, .62f));
    } else ui.fit(t(tr::starting), W / 2, H / 2 - 20, 1200, { c.strong, 32, c.heading }, Align::Center);
    const auto plate = [&](const std::string &text, float a, bool top = false) {
        const Ui::Style s{ c.strong, 24, c.text.alpha(a) }; const std::string words = cut(text, s, 1500); const float w = ui.width(words, s) + 64 + (top ? 44 : 0), y = top ? 44 : H - 120; ui.fill((W - w) / 2, y, w, 60, rgb(0x08070c, .8f * a), 30 * c.round);
        if (top) ui.icon(icon::trophy, (W - w) / 2 + 28, y + 14, 32, c.accent2.alpha(a));
        ui.text(words, W / 2 + (top ? 22 : 0), y + 14, s, Align::Center); };
    const bool noted = note_ > 0 && !notes_.empty(); const float seen = std::min(1.f, note_ * 2);
    if (menu_) {
        const std::vector<int> items = menuItems(); const float w = 780, rowH = 74, h = float(items.size()) * rowH + 130, x = (W - w) / 2, y = (H - h) / 2 - 20;
        ui.fill(x, y, w, h, c.surfaceDeep.alpha(.95f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.5f), 22 * c.round, 1.8f);
        std::string title; if (!systems_.empty() && size_t(file_) < systems_[size_t(system_)].games.size()) title = systems_[size_t(system_)].games[size_t(file_)].name;
        ui.fit(title, W / 2, y + 26, w - 80, { c.strong, 28, c.heading }, Align::Center); const std::string net = netText(); ui.fit(net.empty() ? retro.coreName() : net, W / 2, y + 66, w - 80, { c.body, 18, c.label }, Align::Center);
        const struct { uint32_t icon; const Text *name; } looks[] = { { icon::play, &tr::resume }, { icon::save, &tr::saveHere }, { icon::back, &tr::loadSaved }, { icon::reset, &tr::restart }, { icon::sys_disc, &tr::nextDisc }, { icon::globe, &tr::netTitle }, { icon::gamepad, &tr::padTitle }, { icon::reset, &tr::goBack }, { icon::tv, &tr::screen }, { icon::sparkles, &tr::smooth }, { icon::close, &tr::leave } };
        for (int i = 0; i < int(items.size()); ++i) {
            const auto &l = looks[items[size_t(i)]]; const float ry = y + 108 + float(i) * rowH; const bool on = i == menuRow_;
            if (on) { ui.fill(x + 16, ry + 4, w - 32, rowH - 8, c.accent.alpha(.22f), 13 * c.round); ui.line(x + 16, ry + 4, w - 32, rowH - 8, c.accent, 13 * c.round, 2.4f); }
            const std::string value = items[size_t(i)] == MenuScreen ? (set.crt ? kCrtNames[set.crt] : set.sgsr ? "SGSR 1" : t(tr::sharp)) : items[size_t(i)] == MenuSmooth ? t(set.smoothGames ? tr::on : tr::off) : items[size_t(i)] == MenuDisc ? std::to_string(retro.disc() + 1) + " / " + std::to_string(retro.discs()) : items[size_t(i)] == MenuSave || items[size_t(i)] == MenuLoad ? "‹ " + std::to_string(slot_ + 1) + " / " + std::to_string(RetroPlayer::kSlots) + " ›" : items[size_t(i)] == MenuBack ? t(set.rewind ? tr::on : tr::off) : items[size_t(i)] == MenuNet ? t(retro.net() != Netplay::Off ? tr::on : tr::off) : "";
            ui.icon(l.icon, x + 42, ry + 21, 32, on ? c.accent2 : c.label); ui.fit(t(*l.name), x + 96, ry + 21, value.empty() ? w - 140 : w - 400, { on ? c.strong : c.body, 24, c.text });
            if (!value.empty()) ui.fit(value, x + w - 160, ry + 21, 250, { c.strong, 23, on ? c.heading : c.label }, Align::Center);
        }
        if (const int item = items[size_t(std::min(menuRow_, int(items.size()) - 1))]; (item == MenuSave || item == MenuLoad) && !netOpen_ && !typing()) drawSlot(x + w + 24, y);
        ui.fill(W / 2 - 400, H - 74, 800, 52, rgb(0x08070c, .8f), 26 * c.round);
        if (!typing() && !netOpen_ && !padOpen_) hints({ { "×", t(tr::choose) }, { "○", t(tr::resume) } }, H - 62);
        if (noted) { const Ui::Style s{ c.strong, 24, c.accent2 }; ui.text(cut(notes_.front().text, s, 1500), W / 2, y - 48, s, Align::Center); }
        if (typing()) drawKeys(); else if (netOpen_) drawNet(); else if (padOpen_) drawPad();
    } else if (goingBack_) plate(t(tr::goBack), 1);
    else if (noted) plate(notes_.front().text, seen, notes_.front().top);
    else if (playPicture && (retro.net() == Netplay::Waiting || retro.net() == Netplay::Connecting)) plate(netText(), 1);
    else if (tip_ > 0 && playPicture) plate(t(tr::menuTip), std::min(1.f, tip_ * 2));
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
    if (demo.built < 100) {                            // (once, the first time)
        const float bw = 620; ui.fill(0, 0, W, H, c.bg); top();
        ui.fit(t(tr::building), W / 2, H / 2 - 66, 1500, { c.strong, 34, c.heading }, Align::Center);
        ui.fill(W / 2 - bw / 2, H / 2 + 6, bw, 14, c.text.alpha(.14f), 7 * c.round); ui.shape(FillRight, W / 2 - bw / 2, H / 2 + 6, std::max(14.f, bw * float(demo.built) / 100), 14, c.g0, c.g1, 7 * c.round);
        hints({ { "○", t(tr::back) } }, H - 62);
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
    tag(W - 48, demo.look ? std::to_string(demo.rate) + " fps" : std::string(t(tr::with)), demo.look ? std::string(kCrtNames[demo.look]) : std::to_string(demo.shown) + " fps", true, Align::Right);
    // the controls
    const std::string factor = std::to_string(demo.shown / demo.rate) + (demo.shown % demo.rate ? ".5×" : "×");   // (40 fps on 60 Hz)
    const struct { const Text *name; std::string value; } o[5] = { { &tr::gameRate, std::to_string(demo.rate) + " fps" }, { &tr::factor, demo.look ? std::string(t(tr::off)) : factor },
        { &tr::split, t(demo.compare ? tr::on : tr::off) }, { &tr::slow, t(demo.slow ? tr::on : tr::off) }, { &tr::crt, demo.look ? std::string(kCrtNames[demo.look]) : std::string(t(tr::off)) } };
    const float w = 268, gap = 16, x0 = (W - 5 * w - 4 * gap) / 2, y = H - 178;
    ui.fill(x0 - 24, y - 20, 5 * w + 4 * gap + 48, 184, glass, 22 * c.round);
    if (demo.look || option_ == 4) { const Ui::Style s{ c.body, 21, white, rgb(0, .8f), 3 }; ui.fit(t(tr::crtAlone), W / 2, y - 62, 1500, s, Align::Center); }
    for (int i = 0; i < 5; ++i) {
        const float x = x0 + float(i) * (w + gap); const bool on = option_ == i;
        ui.fill(x, y, w, 86, on ? c.surface.alpha(.95f) : c.surfaceDeep.alpha(.75f), 14 * c.round); ui.line(x, y, w, 86, on ? c.accent : white.alpha(.14f), 14 * c.round, on ? 3 : 1.2f);
        ui.fit(t(*o[i].name), x + w / 2, y + 10, w - 24, { c.body, 19, c.label }, Align::Center); ui.fit(o[i].value, x + w / 2, y + 38, w - 24, { c.strong, 27, white }, Align::Center);
    }
    char ms[96]; std::snprintf(ms, sizeof(ms), "%.1f ms %s", double(demo.ms), t(tr::perFrame));
    if (demo.ms > 0 && !demo.look) ui.text(ms, W - 60, 166, { c.body, 19, white, rgb(0, .8f), 3 }, Align::Right);
    hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 78);
}

// ---- updating

void App::drawUpdate() {
    const Theme &c = th(); const Updater::State u = updater.state();
    backdrop(.55f); top();
    static const Text *const steps[] = { &tr::updChecking, &tr::updDownloading, &tr::updUnpacking, &tr::updReady, &tr::updReady, &tr::updReady, &tr::updNewest };
    static const Text *const reasons[] = { &tr::updOther, &tr::updNetwork, &tr::updNone, &tr::updBroken, &tr::updRoom, &tr::updOther, &tr::updLoader };
    const bool failed = u.stage == VEYU_FAILED, bar = u.stage == VEYU_DOWNLOADING || u.stage == VEYU_UNPACKING;
    const float w = 940, x = (W - w) / 2, h = 380, y = (H - h) / 2;
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.45f), 22 * c.round, 1.8f);
    ui.icon(failed ? icon::close : u.stage == VEYU_NEWEST ? icon::check : icon::refresh, W / 2 - 36, y + 36, 72, c.accent2);
    const std::string title = u.version.empty() ? t(tr::update) : "VeyAmux " + u.version;
    ui.fit(title, W / 2, y + 130, w - 80, { c.strong, 34, c.heading }, Align::Center);
    ui.wrap(t(failed ? *reasons[std::clamp(u.reason, 0, 6)] : *steps[std::clamp(u.stage, 0, 6)]), W / 2, y + 194, w - 140, { c.body, 25, c.text }, Align::Center);
    if (bar) {
        const float bw = w - 200, r = 9 * c.round; ui.fill(W / 2 - bw / 2, y + 268, bw, 18, c.text.alpha(.14f), r);
        if (u.percent > 0) ui.shape(FillRight, W / 2 - bw / 2, y + 268, std::max(18.f, bw * float(std::min(u.percent, 100)) / 100), 18, c.g0, c.g1, r);
        ui.text(std::to_string(u.percent) + " %", W / 2, y + 302, { c.strong, 23, c.label }, Align::Center);
    }
    if (failed) hints({ { "×", t(tr::again) }, { "○", t(tr::back) } }, H - 78); else if (!updater.busy()) hints({ { "○", t(tr::back) } }, H - 78);
}

// ---- settings

bool App::openHdr() const {
    const size_t cut = settingsPath.rfind('/'); if (cut == std::string::npos) return false;
    const std::string path = settingsPath.substr(0, cut) + "/sce_sys/param.json", part = path + ".new"; std::string text;
    if (FILE *f = std::fopen(path.c_str(), "rb")) { char b[4096]; for (size_t n; (n = std::fread(b, 1, sizeof(b), f)) > 0 && text.size() < (1u << 20);) text.append(b, n); std::fclose(f); }
    if (text.find("\"attribute\": 536870912,") != std::string::npos) return true;
    const std::string no = "\"attribute\": 0,"; const size_t at = text.find(no); if (at == std::string::npos) return false;
    text.replace(at, no.size(), "\"attribute\": 536870912,");
    FILE *f = std::fopen(part.c_str(), "wb"); if (!f) return false;
    bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size(); ok &= std::fclose(f) == 0; ok = ok && std::rename(part.c_str(), path.c_str()) == 0; if (!ok) std::remove(part.c_str());
    logLine("screen: HDR for the next time VeyAmux is added: %s", ok ? "written" : "could not be written"); return ok;
}
void App::drawHdr() {
    const Theme &c = th(); const Text &words = hdrStep_ == 1 ? tr::hdrHow : hdrStep_ == 2 ? tr::hdrReady : tr::hdrFailed;
    const float w = 980, x = (W - w) / 2, text = ui.wrap(t(words), 0, 0, w - 120, { c.body, 25 }, Align::Center, 0, true), h = 190 + text, y = (H - h) / 2;
    ui.fill(0, 0, W, H, rgb(0).alpha(.6f)); ui.fill(x, y, w, h, c.surfaceDeep, 22 * c.round); ui.line(x, y, w, h, c.accent, 22 * c.round, 2.2f);
    ui.text("HDR", W / 2, y + 38, { c.strong, 36, c.heading }, Align::Center); ui.wrap(t(words), W / 2, y + 104, w - 120, { c.body, 25, c.text }, Align::Center);
    if (hdrStep_ == 1) hints({ { "×", t(tr::hdrDo) }, { "○", t(tr::back) } }, H - 78); else hints({ { "○", t(tr::back) } }, H - 78);
}
void App::drawSettings() {
    const Theme &c = th();
    backdrop(.55f); top();
    const float w = 1040, rowH = 47, x = (W - w) / 2, h = SetRows * rowH + 40, y = 154;
    ui.text(t(tr::settings), x + 4, 94, { c.head, 44 * c.headScale, c.heading, c.bg.alpha(.8f), 3, c.headCaps });
    ui.fill(x, y, w, h, c.surfaceDeep.alpha(.94f), 22 * c.round); ui.line(x, y, w, h, set.theme == Retro ? rgb(0) : c.accent.alpha(.4f), 22 * c.round, 1.8f);
    static const Text achievements = { { "RetroAchievements", "RetroAchievements", "RetroAchievements", "RetroAchievements", "RetroAchievements", "RetroAchievements", "RetroAchievements", "RetroAchievements" } };
    const struct { uint32_t icon; const Text *name; std::string value; } rows[SetRows] = { { icon::sparkles, &tr::theme, th().title }, { icon::globe, &tr::language, kLanguageNames[set.language] }, { set.music ? icon::music : icon::music_off, &tr::music, t(set.music ? tr::on : tr::off) },
        { icon::volume, &tr::volume, "" }, { icon::waves, &tr::moving, t(set.moving ? tr::on : tr::off) },
        { icon::sparkles, &tr::hdrScreen, t(hdrClosed && set.hdr ? tr::hdrClosed : set.hdr == 1 ? tr::liveAuto : set.hdr ? tr::on : tr::off) }, { icon::sparkles, &tr::hdrShine, t(set.shine ? tr::on : tr::off) }, { icon::sparkles, &tr::hdrWhite, std::to_string(set.white) + " nits" },
        { icon::tv, &tr::filmSpeakers, t(set.speakers == 0 ? tr::soundStereo : set.speakers == 1 ? tr::soundWide : tr::soundHead) }, { icon::trophy, &achievements, ra.user().empty() ? t(tr::raSignIn) : ra.user() },
        { icon::sparkles, &tr::tryTitle, "" }, { icon::tv, &tr::fpsPanel, t(set.fps ? tr::on : tr::off) },
        { icon::flask, &tr::withNexhen, !set.nexhen ? t(tr::off) : games.nexhenThere() ? t(tr::liveAuto) + std::string(" · ") + t(tr::nexhenRuns) : t(tr::liveAuto) },
        { icon::flask, &tr::testVersions, t(set.tests ? tr::on : tr::off) },
        { icon::refresh, &tr::update, set.tests && !built.empty() ? built : std::string(VEYAMUX_VERSION) }, { icon::power, &tr::quit, "" } };
    for (int i = 0; i < SetRows; ++i) {
        const float ry = y + 20 + float(i) * rowH; const bool on = setting_ == i;
        if (on) { ui.fill(x + 16, ry + 4, w - 32, rowH - 8, c.accent.alpha(.20f), 14 * c.round); ui.line(x + 16, ry + 4, w - 32, rowH - 8, c.accent, 14 * c.round, 2.4f); }
        ui.icon(rows[i].icon, x + 44, ry + 9, 32, on ? c.accent2 : c.label); ui.fit(t(*rows[i].name), x + 102, ry + 11, 480, { on ? c.strong : c.body, 25, c.text });
        const float vx = x + w - 230;
        if (i == SetVolume) { for (int k = 0; k < 10; ++k) ui.fill(vx - 124 + float(k) * 26, ry + 13, 20, 24, k < set.volume ? mix(c.g0, c.g1, float(k) / 9) : c.text.alpha(.13f), 5 * c.round); }
        else if (i < SetQuit) { ui.fit(rows[i].value, vx, ry + 11, 280, { c.strong, 25, on ? c.heading : c.label }, Align::Center); if (on && i < SetUpdate && i != SetAchievements && i != SetTry) { ui.text("‹", vx - 168, ry + 7, { Bold, 32, c.accent2 }); ui.text("›", vx + 156, ry + 7, { Bold, 32, c.accent2 }); } }
    }
    ui.text("VeyAmux " VEYAMUX_VERSION " · GPL-3.0 · Nexus 3: 8BiTw0LF · PS5 Vulkan: Mihawk · Mesa RADV", W / 2, y + h + 22, { c.body, 18, c.label, c.bg.alpha(.8f), 2 }, Align::Center);
    if (typing()) drawKeys(); else if (raOpen_) drawRa(); else if (hdrStep_) drawHdr(); else hints({ { "×", t(tr::choose) }, { "○", t(tr::back) } }, H - 78);
}

void App::draw() {
    ui.begin();
    switch (page) { case Page::Update: drawUpdate(); break; case Page::Tube: drawTube(); break;
    case Page::Media: drawMedia(); break; case Page::Film: drawFilm(); if (tubeFilm_) drawTubeFilm(); break; case Page::Moon: drawMoon(); break; case Page::Live: drawLive(); break; case Page::Start: drawStart(); break; case Page::GameList: drawGames(); break; case Page::Remote: case Page::Stream: drawServices(); break; case Page::RetroList: drawRetro(); break; case Page::Play: drawPlay(); break; case Page::Demo: drawDemo(); break; case Page::Settings: drawSettings(); break; }
    if (leaving_ > 0) ui.fill(0, 0, W, H, rgb(0, std::clamp(leaving_ * .8f, 0.f, .6f)));
}

}  // namespace vey
