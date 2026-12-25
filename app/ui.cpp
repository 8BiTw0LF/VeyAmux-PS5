#include "ui.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>

namespace vey {

Color mix(Color a, Color b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t }; }

std::vector<uint32_t> decode(std::string_view s, bool caps) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t c = uint8_t(s[i]);
        const int n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
        if (n == 0 || i + size_t(n) > s.size()) { out.push_back('?'); ++i; continue; }
        uint32_t cp = n == 1 ? c : c & (0x7Fu >> n);
        bool ok = true;
        for (int k = 1; k < n; ++k) { const uint8_t b = uint8_t(s[i + size_t(k)]); ok = ok && (b & 0xC0) == 0x80; cp = cp << 6 | (b & 0x3Fu); }
        if (!ok) { out.push_back('?'); ++i; continue; }
        i += size_t(n);
        if (caps) {
            if ((cp >= 'a' && cp <= 'z') || (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) || (cp >= 0x430 && cp <= 0x44F)) cp -= 32;
            else if (cp >= 0x450 && cp <= 0x45F) cp -= 80;
            else if (cp == 0x153) cp = 0x152;
        }
        out.push_back(cp);
    }
    return out;
}

bool Ui::load(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> data{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
    size_t at = 0;
    bool ok = true;
    const auto take = [&](void *to, size_t n) { if (at + n > data.size()) { ok = false; std::memset(to, 0, n); return; } std::memcpy(to, data.data() + at, n); at += n; };
    char magic[4]; uint32_t count = 0, unused = 0;
    take(magic, 4); take(&pad_, 4); take(&count, 4); take(&unused, 4);
    if (!ok || std::memcmp(magic, "VUI1", 4) != 0 || count != FontCount) return false;
    for (Face &face : faces_) {
        uint32_t n = 0;
        take(&face.ascent, 4); take(&face.descent, 4); take(&n, 4); take(&unused, 4);
        for (uint32_t i = 0; ok && i < n; ++i) { uint32_t cp = 0; Glyph g{}; take(&cp, 4); take(&g, sizeof(g)); face.glyphs[cp] = g; }
    }
    return ok;
}

void Ui::shape(Kind kind, float x, float y, float w, float h, Color a, Color b, float radius, float line, float soft) {
    if (w <= 0 || h <= 0) return;
    quads_.push_back({ { x, y, w, h }, { 0, 0, 1, 1 }, { a.r, a.g, a.b, a.a }, { b.r, b.g, b.b, b.a }, { radius, line, soft, float(kind) } });
}
void Ui::picture(Kind kind, float x, float y, float w, float h, float layer, Color t, float radius, const float *uv) {
    Quad q{ { x, y, w, h }, { 0, 0, 1, 1 }, { t.r, t.g, t.b, t.a }, { 0, 0, 0, 0 }, { radius, layer, 0, float(kind) } };
    if (uv) std::copy(uv, uv + 4, q.uv);
    quads_.push_back(q);
}

// a glyph the font has not is taken from Inter
const Ui::Glyph *Ui::find(Font font, uint32_t cp, Font *used) const {
    for (const Font f : { font, font == Mono ? Body : Bold }) {
        const auto it = faces_[f].glyphs.find(cp);
        if (it != faces_[f].glyphs.end()) { *used = f; return &it->second; }
    }
    const auto it = faces_[font].glyphs.find('?');
    *used = font;
    return it == faces_[font].glyphs.end() ? nullptr : &it->second;
}

void Ui::tube(float x, float y, float w, float h, float lines, float light) {
    quads_.push_back({ { x, y, w, h }, { 0, 0, 1, 1 }, { light, light, light, 1 }, { 0, 0, 0, 0 }, { 0, lines, 0, float(Tube) } });
}

void Ui::icon(uint32_t id, float x, float y, float size, Color c) {
    const auto it = faces_[Icons].glyphs.find(id);
    if (it == faces_[Icons].glyphs.end()) return;
    const Glyph &g = it->second;
    // (an icon's field spans the same number of atlas pixels as a glyph's, on a 96 pixel em)
    quads_.push_back({ { x + g.ox * size, y + g.oy * size, g.w * size, g.h * size }, { g.uv[0], g.uv[1], g.uv[2], g.uv[3] },
                       { c.r, c.g, c.b, c.a }, { 0, 0, 0, 0 }, { 0, 0, 2.f * pad_ * 64.f / 96.f * size, float(TextKind) } });
}

float Ui::width(std::string_view text, const Style &s) const {
    float w = 0; Font used;
    for (const uint32_t cp : decode(text, s.caps)) if (const Glyph *g = find(s.font, cp, &used)) w += g->advance * s.size;
    return w;
}

float Ui::text(std::string_view text, float x, float y, const Style &s, Align align) {
    const float w = align == Align::Left ? 0 : width(text, s);
    x -= align == Align::Center ? w / 2 : align == Align::Right ? w : 0;
    const float start = x, base = y + (lineHeight(s) - (faces_[s.font].ascent + faces_[s.font].descent) * s.size) / 2 + faces_[s.font].ascent * s.size;
    Font used;
    for (const uint32_t cp : decode(text, s.caps)) {
        const Glyph *g = find(s.font, cp, &used);
        if (!g) continue;
        if (g->w > 0)
            quads_.push_back({ { x + g->ox * s.size, base + g->oy * s.size, g->w * s.size, g->h * s.size }, { g->uv[0], g->uv[1], g->uv[2], g->uv[3] },
                               { s.color.r, s.color.g, s.color.b, s.color.a }, { s.outline.r, s.outline.g, s.outline.b, s.outline.a },
                               { 0, std::min(s.outlineWidth, pad_ * s.size * 0.85f), 2.f * pad_ * s.size, float(TextKind) } });
        x += g->advance * s.size;
    }
    return x - start;
}

void Ui::fit(std::string_view t, float x, float y, float room, Style s, Align align) {
    const float w = width(t, s), full = lineHeight(s);
    if (w > room) s.size *= room / w;
    text(t, x, y + (full - lineHeight(s)) / 2, s, align);
}

float Ui::wrap(std::string_view t, float x, float y, float room, const Style &s, Align align, int maxLines, bool measure) {
    const auto broken = [&](float width_) {
        std::vector<std::string> lines(1);
        size_t at = 0;
        while (at < t.size()) {
            size_t end = t.find_first_of(" \n", at);
            if (end == std::string_view::npos) end = t.size();
            const std::string word(t.substr(at, end - at));
            const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
            if (!lines.back().empty() && width(longer, s) > width_) lines.push_back(word); else lines.back() = longer;
            if (end < t.size() && t[end] == '\n') lines.emplace_back();
            at = end + 1;
        }
        return lines;
    };
    std::vector<std::string> lines = broken(room);
    // centred lines are made about equally long, so that no single word is left on the last one
    if (align == Align::Center && lines.size() > 1 && lines.size() < 5 && (maxLines == 0 || int(lines.size()) <= maxLines))
        for (float narrow = room * .95f; narrow > room * .5f; narrow -= room * .05f) { auto tried = broken(narrow); if (tried.size() != lines.size()) break; lines = std::move(tried); }
    if (maxLines > 0 && int(lines.size()) > maxLines) { lines.resize(size_t(maxLines)); lines.back() += "…"; }
    if (!measure) for (size_t i = 0; i < lines.size(); ++i) text(lines[i], x, y + float(i) * lineHeight(s), s, align);
    return float(lines.size()) * lineHeight(s);
}

}  // namespace vey
