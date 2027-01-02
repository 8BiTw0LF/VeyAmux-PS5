// VeyAmux's pages: what they show, and what the pad does on them. No Vulkan and nothing of the console in here.
#pragma once
#include <atomic>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "achievements.h"
#include "buttons.h"
#include "crt_looks.h"
#include "../helper/protocol.h"
#include "games.h"
#include "update.h"
#include "library.h"
#include "live/moonlight.h"
#include "media/library.h"
#include "media/player.h"
#include "recent.h"
#include "retro.h"
#include "services.h"
#include "strings.h"
#include "theme.h"
#include "tube/tube.h"
#include "twitch/twitch.h"
#include "ui.h"

#define VEYAMUX_VERSION "0.3.1"

namespace vey {

enum class Page { Start, GameList, RetroList, Remote, Stream, Play, Demo, Settings, Update, Media, Film, Moon, Live, Tube };

// what a console game can start with (Games::start): 0 as usual, 1 frame generation, 1 + n old screen n, and in a PS4 game: frame generation and larger pictures, or only these
enum { WayBoth = CrtLooks + 1, WayLarge, Ways };
struct Settings { int theme = Vice, language = 0, volume = 5, crt = 0; bool covers = false, music = true, moving = true, smooth = true, smoothGames = true, sgsr = false, rewind = true, tests = false, fps = false; int hdr = 1, white = 203; bool shine = false, nexhen = true; std::map<std::string, std::string> core; std::map<std::string, int> ways; std::map<std::string, buttons::Map> pads; std::string server, host; int speakers = 1, liveHeight = 1080, liveRate = 60, liveSpeed = 0; bool liveNumbers = false; int words = 1; int tubeHeight = 2160, tubeSkip = 1; bool twitchOwn = false, twitchChat = true; bool tubeTitles = true, tubeShorts = false, tubeUnseen = false; };   // server, host: the addresses typed last; speakers: a film's sound: 0 stereo, 1 7.1, 2 made for headphones; core: the one picked for a system; frames: the PS5 games with frame generation

struct Demo {
    int look = 0;                                      // an old screen (crt.h) instead of frame generation: one or the other
    int rate = 30, wanted = 120, shown = 60;     // the game's fps, the fps wanted, and what the screen can show of it
    bool compare = true, slow = false, ok = true, restart = true;
    float ms = 0;                                      // the graphics chip's time for a generated frame
    std::atomic<int> built{ 0 };                       // the scene: how much of its world is there, in percent; 100: it can be shown
    float swim[5] = {};                                // the pad steers through it: forward, right, up, and the look, -1..1
    bool fast = false;
};

class App {
public:
    Ui ui;
    Settings set;
    Page page = Page::Start;
    Games games;
    Recent recent;                                           // what was played last
    Updater updater;
    bool openHdr() const;                                    // VeyAmux is one with HDR from the next time it is added to the console
    void save() const;                                       // the settings
    bool hdrClosed = false;                                  // filled by the program: the console gives VeyAmux no HDR as it was added
    bool hdrShown = false;                                   // filled by the program: the screen shows HDR now
    bool testsChosen = false;                                // else a test version goes on with test versions
    std::string built;                                       // the version with the day and time it was made, for test versions
    Demo demo;
    Library library;
    vey::Live live; Moonlight moon;                          // games that are played on a PC, and how they arrive (moon is closed first)
    RaAccount ra;                                            // RetroAchievements
    RetroPlayer retro;                                       // the game that runs on Page::Play
    float playAspect = 4.f / 3; int playLines = 224; bool playPicture = false;     // the picture the program has ready for it
    void playRect(float &x, float &y, float &w, float &h) const { w = 1920; h = w / playAspect; if (h > 1080) { h = 1080; w = h * playAspect; } x = (1920 - w) / 2; y = (1080 - h) / 2; }
    YouTube tube; Twitch twitch;                             // YouTube and Twitch
    MediaLibrary media; Player player;                       // Jellyfin and Plex, and the film that plays
    std::string dataFolder = "/data/veyamux";
    float filmAspect = 16.f / 9; bool filmPicture = false, filmGenerating = false, filmStarted = false;     // filled by the program; filmStarted: another film begins
    std::map<std::string, int> coverLayer;             // where a game's picture is; filled by the program
    std::vector<std::string> coversWanted;             // the ones the page would show
    std::string settingsPath;
    bool test = false, quit = false, changed = false, backdropStale = true;
    float time = 0;
    double refresh = 60;

    void load();
    void begin();                                            // when the folders are known: looks for the games
    void input(uint32_t held, uint32_t pressed);
    void play(const RetroPad *pads, int count, uint32_t raw, float dt);   // the controllers while a retro game runs (raw: player 1's)
    void liveControl(const LivePad *pads, int count, float dt);           // the controllers while a game is played on a PC
    bool menuOpen() const { return menu_; }
    void update(float dt);
    void draw();

private:
    const char *t(const Text &x) const { return x.in[set.language]; }
    const Theme &th() const { return kThemes[set.theme]; }
    void go(Page p);
    void theme(int step);
    void press(uint32_t button);
    void backdrop(float dim = 0);
    void top();
    struct Hint { const char *button; const char *text; };
    void hints(const std::vector<Hint> &list, float y);
    void button(const char *glyph, float x, float y, float size);
    void primary(float x, float y, float w, float h, const std::string &text, bool lit);
    void drawStart(); void drawGames(); void drawServices(); void drawEmpty(); void drawChoice(const Played &p, int now); void drawDemo(); void drawHdr(); void drawSettings(); void drawUpdate(); void drawRetro(); void drawPlay();
    std::string cut(std::string text, const Ui::Style &s, float width) const;
    void startRetro(); void leaveRetro(); void menuPress(int dx, bool ok);
    std::vector<int> menuItems() const;
    void padPress(uint32_t b, int dy, uint32_t held); void drawPad(); void drawSlot(float x, float y); buttons::Map &padOf() { return set.pads.try_emplace(systemId_, buttons::usual()).first->second; }
    std::vector<RetroPlayer::Slot> slots_; int slot_ = 0, padRow_ = 0; bool padOpen_ = false, padAsks_ = false, goingBack_ = false; uint32_t padBefore_ = 0;
    std::string corePath(const RetroSystem &s) const;
    void tiles(float y);
    float tilesHeight() const;
    void startDemo();
    void leaveFor(float dt); void recentUpdate(float dt); void startRecent(const Played &p); void beginLive(const Played &p);
    std::vector<Played> recents_; Played starting_, retroWanted_; float recentAt_ = 0; bool fromStart_ = false;      // fromStart_: back there when the game is over
    // Jellyfin and Plex (media/pages.cpp)
    void openMedia(MediaLibrary::Kind kind); void mediaPress(uint32_t b, int dx, int dy); void filmPress(uint32_t b, int dx, int dy); void mediaUpdate(float dt);
    void startFilm(const MediaItem &item, bool fromStart); void leaveFilm(); bool poster(const MediaItem &m, float x, float y, float w, float h, float radius, float a);
    std::string qrText_; std::vector<std::string> qr_; int covered_ = 0, libraryAt_ = 0;
    void drawMedia(); void drawSignIn(); void drawCode(float mid, float y, float w, const Text &how, const std::string &address, const std::string &code, const std::string &link); void drawFilmChoice(); void drawFilm();
    MediaLibrary::Kind mediaKind_ = MediaLibrary::Kind::Jellyfin; MediaLibrary::View mediaView_; MediaItem chosenItem_, film_; std::vector<int> places_;      // places_: what was picked on each level above
    int mediaPicked_ = 0, mediaNumber_ = -1, signRow_ = 0; float mediaScroll_ = 0, osd_ = 0, seekSoon_ = 0, wordsShown_ = 0; double seekWanted_ = -1, skipTo_ = 0;
    bool mediaChosen_ = false, mediaStart_ = false, mediaPlaceKept_ = false, nextOffered_ = false, filmTold_ = false;
    // typing, netplay and RetroAchievements (online.cpp)
    enum class Typing { Nothing, Server, Pc, Host, RaUser, RaPassword, Search, Media };
    void type(Typing what, const std::string &start); void keysPress(uint32_t b, int dx, int dy); void drawKeys(); bool typing() const { return typing_ != Typing::Nothing; }
    void card(const std::string &title, const std::string &text, const std::vector<std::string> &choices, int on);
    std::string netText() const; void netPress(uint32_t b, int dy); void drawNet(); void raPress(uint32_t b); void drawRa();
    Typing typing_ = Typing::Nothing; std::string typed_, raUser_, netHere_; int keyX_ = 0, keyY_ = 0, sheet_ = 0, netRow_ = 0; bool netOpen_ = false, raOpen_ = false; int hdrStep_ = 0;        // hdrStep_: 1 what has to be done for HDR, 2 it is ready, 3 it could not be written

    // YouTube and Twitch (tube/pages.cpp): site_ is the one that is shown
    Site *site_ = &tube; bool onTwitch() const { return site_ == static_cast<const Site *>(&twitch); } int siteOptions() const { return onTwitch() ? int(Twitch::Options) : int(YouTube::Options); } int sitePlaces() { return onTwitch() ? int(Twitch::Places) - !twitch.canSignIn() : int(YouTube::Places); }
    void openTube(bool twitch = false); float chatWidth() const { return tubeFilm_ && set.twitchChat && tubeLive_ ? 400.f : 0.f; } void drawChat(); std::deque<Said> said_; int saidSeen_ = 0, spared_ = 0; void tubeWishes(); void tubePress(uint32_t b, int dx, int dy); void tubeUpdate(float dt); void drawTube(); const TubeItem *tubeItem() const; std::vector<std::string> tubeOptions() const;
    void startTube(const TubeItem &item, double from); void leaveTube(); bool tubeFilmPress(uint32_t b, int dx, int dy); void tubeFilmUpdate(float dt); void drawTubeFilm(); std::vector<int> tubeRows() const;
    std::string tubeNextTitle() { TubeItem n; return site_->next(n) ? std::string(t(tr::tubeNext)) + ":  " + n.title : ""; }
    Site::View tubeView_; int tubeSeen_ = 0, tubePlace_ = YouTube::Home, tubeHere_ = YouTube::Home, tubeLine_ = 0, tubeCol_ = 0, tubeRow_ = 0, tubeTries_ = 0; std::vector<int> tubeCols_; std::vector<std::pair<int, int>> tubeWay_; float tubeScroll_ = 0, tubeSide_ = 0, tubeSaid_ = 0, tubeAgain_ = 0; double tubeSpeed_ = 1, tubeHigh_ = 0; std::set<double> tubeSkipped_;
    bool tubeLive_ = false, tubeMenu_ = true, tubeCard_ = false, tubeFilm_ = false, tubeOpened_ = false, tubeOver_ = false;       // tubeFilm_: what plays on Page::Film is site_'s
    // Moonlight (live/pages.cpp)
    void openMoon(); void moonPress(uint32_t b, int dx, int dy); void moonUpdate(float dt); void drawMoon(); void drawLive(); void leaveLive(bool quit); std::vector<std::string> moonChoices() const;
    Moonlight::View moonView_; int moonPicked_ = 0, moonAt_ = 0, moonRow_ = 0; float moonScroll_ = 0, liveClick_ = 0; bool moonCard_ = false; std::string liveName_; uint32_t liveBefore_ = 0;
    int row_ = 0, col_ = 0, picked_ = 0, option_ = 0, setting_ = 0;
    float scroll_ = 0, fade_ = 0, leaving_ = -1, closing_ = 0, repeat_ = 0, glowTime_ = 0;
    uint32_t repeating_ = 0;
    std::vector<Game> list_;                           // the games; services_: what the Remote Play or Streaming page shows
    std::vector<ServiceEntry> services_;
    bool servicePage() const { return page == Page::Remote || page == Page::Stream; }
    bool about_ = false;                               // where a missing one comes from is on the screen
    Game chosen_;                                      // the game whose choices are open (empty: none)
    // one of the ways, never two. `by`: the next one this game can have. A PS5 game draws for 4K itself: nothing to enlarge
    int way(const Game &g) const { const auto w = set.ways.find(g.id); return w == set.ways.end() || !wayFits(g, w->second) ? 0 : w->second; }
    static bool wayFits(const Game &g, int way) { return way < WayBoth || veyd_ps4(g.id.c_str()); }
    static constexpr int kWays[Ways] = { 0, 1, WayBoth, WayLarge, 1 + CrtGeom, 1 + CrtLottes, 1 + CrtEasymode, 1 + CrtZfast, 1 + CrtLcd };
    template <class Fits> static int wayAfter(int now, int by, Fits fits) { int at = int(std::find(kWays, kWays + Ways, now) - kWays) % Ways; do at = (at + by + Ways) % Ways; while (!fits(kWays[at])); return kWays[at]; }
    void nextWay(const Game &g, int by) { const int to = wayAfter(way(g), by, [&](int w) { return wayFits(g, w); }); if (to) set.ways[g.id] = to; else set.ways.erase(g.id); save(); }
    // the same question for a game that was played last. A game of the console's own has its own answer; all retro games share one, as in their menu, and so do the games from a PC, which have no old screens
    Played asked_;                                     // the game it is about (empty: none)
    int askedWay() const; void nextAsked(int by);
    Games::State state_ = Games::State::Looking;
    // retro games
    std::vector<RetroSystem> systems_;
    int system_ = 0, file_ = 0, side_ = 0, menuRow_ = 0;       // side_: 0 the systems, 1 the games
    float systemScroll_ = 0, fileScroll_ = 0, touch_ = 0, select_ = 0, tip_ = 0, note_ = 0;
    bool menu_ = false, touchUsed_ = false, waitRelease_ = false;
    struct Shown { std::string text; bool top; }; std::deque<Shown> notes_;      // top: achievements, at the top of the screen
    std::string systemId_;
};

}  // namespace vey
