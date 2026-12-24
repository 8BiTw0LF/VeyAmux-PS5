// VeyAmux for PS5 - what a page draws with: rectangles, text and icons, collected into one list a frame.
// All measures are in units of a 1920 x 1080 screen; the shader (shaders/glsl/veyamux/ui.frag) draws them sharp at 4K.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vey {

struct Color { float r = 1, g = 1, b = 1, a = 1; Color alpha(float k) const { return { r, g, b, a * k }; } };
constexpr Color rgb(uint32_t v, float a = 1.f) { return { float(v >> 16 & 255) / 255.f, float(v >> 8 & 255) / 255.f, float(v & 255) / 255.f, a }; }
Color mix(Color a, Color b, float t);

struct Quad { float rect[4], uv[4], c0[4], c1[4], p[4]; };   // ui.glsl
enum Kind { TextKind, FillDown, FillRight, Line, Glow, Cover, Logo, Backdrop, PictureA, PictureB, Tube };
enum Font { Body, Bold, Mono, MonoBold, Capitals, Pixel, Icons, FontCount };
enum class Align { Left, Center, Right };

class Ui {
public:
    bool load(const std::string &binPath);            // ui.bin (tools/bake_ui.py)
    void begin() { quads_.clear(); }
    const std::vector<Quad> &quads() const { return quads_; }

    void fill(float x, float y, float w, float h, Color c, float radius = 0) { shape(FillDown, x, y, w, h, c, c, radius); }
    void shape(Kind kind, float x, float y, float w, float h, Color c0, Color c1, float radius = 0, float line = 0, float soft = 0);
    void line(float x, float y, float w, float h, Color c, float radius, float width) { shape(Line, x, y, w, h, c, c, radius, width); }
    void glow(float x, float y, float w, float h, Color c, float radius, float soft, float width = 3) { shape(Glow, x, y, w, h, c, c, radius, width, soft); }
    void picture(Kind kind, float x, float y, float w, float h, float layer, Color tint = {}, float radius = 0, const float *uv = nullptr);
    void tube(float x, float y, float w, float h, float lines, float light);   // picture B on an old television
    void icon(uint32_t id, float x, float y, float size, Color c);

    struct Style { Font font = Body; float size = 24; Color color; Color outline{ 0, 0, 0, 0 }; float outlineWidth = 0; bool caps = false; };
    float width(std::string_view text, const Style &s) const;
    // the baseline lies so that `y` is the top of the line; returns the text's width
    float text(std::string_view text, float x, float y, const Style &s, Align align = Align::Left);
    // one line that shrinks to fit `room`
    void fit(std::string_view text, float x, float y, float room, Style s, Align align = Align::Left);
    // wrapped at words; returns the height. maxLines 0: as many as it takes. measure: draws nothing
    float wrap(std::string_view text, float x, float y, float room, const Style &s, Align align = Align::Left, int maxLines = 0, bool measure = false);
    static float lineHeight(const Style &s) { return s.size * 1.25f; }

private:
    struct Glyph { float uv[4], ox, oy, w, h, advance; };
    struct Face { float ascent = 0, descent = 0; std::unordered_map<uint32_t, Glyph> glyphs; };
    const Glyph *find(Font font, uint32_t cp, Font *used) const;
    Face faces_[FontCount];
    float pad_ = 0;
    std::vector<Quad> quads_;
};

std::vector<uint32_t> decode(std::string_view utf8, bool caps);

}  // namespace vey
