// VeyAmux's pages: what they show, and what the pad does on them. No Vulkan and nothing of the console in here.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "games.h"
#include "strings.h"
#include "theme.h"
#include "ui.h"

namespace vey {

enum class Page { Start, GameList, Demo, Settings };

struct Settings { int theme = Vice, language = 0, volume = 5; bool music = true, moving = true; };

struct Demo {
    int preset = 0, factor = 4, shown = 60;            // factor: frames for each of the game's (as many as the screen shows)
    bool sixty = false, compare = true, slow = false, ok = true, restart = true;
    float ms = 0;                                      // the graphics chip's time for a generated frame
    int rate() const { return sixty ? 60 : 30; }
};

class App {
public:
    Ui ui;
    Settings set;
    Page page = Page::Start;
    Games games;
    Demo demo;
    std::map<std::string, int> coverLayer;             // where a game's picture is; filled by the program
    std::vector<std::string> coversWanted;             // the ones the page would show
    std::string settingsPath;
    bool test = false, quit = false, changed = false, backdropStale = true;
    float time = 0;
    double refresh = 60;

    void load();
    void input(uint32_t held, uint32_t pressed);
    void update(float dt);
    void draw();

private:
    const char *t(const Text &x) const { return x.in[set.language]; }
    const Theme &th() const { return kThemes[set.theme]; }
    void save() const;
    void go(Page p);
    void theme(int step);
    void press(uint32_t button);
    void backdrop(float dim = 0);
    void top();
    struct Hint { const char *button; const char *text; };
    void hints(const std::vector<Hint> &list, float y);
    void button(const char *glyph, float x, float y, float size);
    void primary(float x, float y, float w, float h, const std::string &text, bool lit);
    void drawStart(); void drawGames(); void drawDemo(); void drawSettings();
    void tiles(float y);
    float tilesHeight() const;
    void startDemo(int preset);

    int row_ = 0, col_ = 0, picked_ = 0, option_ = 0, setting_ = 0;
    float scroll_ = 0, fade_ = 0, leaving_ = -1, repeat_ = 0, glowTime_ = 0;
    uint32_t repeating_ = 0;
    std::vector<Game> list_;
    Games::State state_ = Games::State::Looking;
};

}  // namespace vey
