#include "canvas.hpp"
#include <algorithm>
#include <cmath>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "../third_party/stb_truetype.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace ed::window {

struct Letters::Font { stbtt_fontinfo info{}; bool ok = false; float unit = 1; };

Letters::Letters(const unsigned char* font) : font_(std::make_unique<Font>()) {
    const int at = font ? stbtt_GetFontOffsetForIndex(font, 0) : -1;
    font_->ok = at >= 0 && stbtt_InitFont(&font_->info, font, at);
    if (font_->ok) font_->unit = stbtt_ScaleForMappingEmToPixels(&font_->info, 1.0f);
}
Letters::~Letters() = default;
bool Letters::ok() const { return font_->ok; }

float Letters::width(std::string_view text, float size) {
    float x = 0; for (std::size_t at = 0; at < text.size();) x += shape(next_letter(text, at), size, 0).advance;
    return x;
}
const Letters::Shape& Letters::shape(char32_t letter, float size, int quarter) {
    const std::tuple key{letter, int(size * 64), quarter};
    if (const auto it = shapes_.find(key); it != shapes_.end()) return it->second;
    if (shapes_.size() > 4000) shapes_.clear();
    Shape s;
    if (font_->ok) {
        const float scale = font_->unit * size * 0.8f; const int glyph = stbtt_FindGlyphIndex(&font_->info, int(letter));
        int advance = 0, x1 = 0, y1 = 0; stbtt_GetGlyphHMetrics(&font_->info, glyph, &advance, nullptr); s.advance = float(advance) * scale;
        stbtt_GetGlyphBitmapBoxSubpixel(&font_->info, glyph, scale, scale, float(quarter) / 4, 0, &s.left, &s.top, &x1, &y1);
        s.width = std::clamp(x1 - s.left, 0, 1024); s.height = std::clamp(y1 - s.top, 0, 1024); s.cover.resize(std::size_t(s.width) * std::size_t(s.height));
        if (!s.cover.empty()) stbtt_MakeGlyphBitmapSubpixel(&font_->info, s.cover.data(), s.width, s.height, s.width, scale, scale, float(quarter) / 4, 0, glyph);
    }
    return shapes_.emplace(key, std::move(s)).first->second;
}

char32_t next_letter(std::string_view text, std::size_t& at) {
    const auto first = static_cast<unsigned char>(text[at++]); if (first < 0x80) return first;
    int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0; char32_t code = first & (0x3F >> more);
    while (more-- && at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) code = code << 6 | (static_cast<unsigned char>(text[at++]) & 0x3F);
    return code;
}

static std::uint8_t mix(int under, int over, int strength) { return std::uint8_t((over * strength + under * (255 - strength) + 127) / 255); }

Area Canvas::cut(Area a) const {
    const int x1 = std::min(a.x + a.w, width), y1 = std::min(a.y + a.h, height); a.x = std::max(a.x, 0); a.y = std::max(a.y, 0);
    a.w = std::max(0, x1 - a.x); a.h = std::max(0, y1 - a.y); return a;
}
void Canvas::fill(Area area, Colour c, int strength) {
    const auto a = cut(area);
    for (int y = a.y; y < a.y + a.h; ++y) { auto* to = &rgb[(std::size_t(y) * std::size_t(width) + std::size_t(a.x)) * 3];
        for (int x = 0; x < a.w; ++x, to += 3) { to[0] = mix(to[0], c.r, strength); to[1] = mix(to[1], c.g, strength); to[2] = mix(to[2], c.b, strength); } }
}
void Canvas::fade(Area area, Colour top, Colour bottom) {
    for (int y = 0; y < area.h; ++y) { const int s = area.h > 1 ? y * 255 / (area.h - 1) : 0; fill({area.x, area.y + y, area.w, 1}, {mix(top.r, bottom.r, s), mix(top.g, bottom.g, s), mix(top.b, bottom.b, s)}); }
}
void Canvas::picture(const Picture& p, Area to, bool mirrored, bool upside_down) {
    if (p.empty() || to.w < 1 || to.h < 1) return;
    const auto a = cut(to);
    for (int y = a.y; y < a.y + a.h; ++y) for (int x = a.x; x < a.x + a.w; ++x) {
        int u = int((x - to.x) * std::int64_t(p.width) / to.w), v = int((y - to.y) * std::int64_t(p.height) / to.h); if (mirrored) u = p.width - 1 - u; if (upside_down) v = p.height - 1 - v;
        const auto* from = &p.rgba[(std::size_t(v) * std::size_t(p.width) + std::size_t(u)) * 4];
        if (!from[3]) continue;
        auto* dot = &rgb[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 3]; for (int c = 0; c < 3; ++c) dot[c] = mix(dot[c], from[c], from[3]);
    }
}
void Canvas::copy(const std::uint8_t* dots, int w, int h, Area to, int strength) {
    if (w < 1 || h < 1 || to.w < 1 || to.h < 1) return;
    const auto a = cut(to);
    for (int y = a.y; y < a.y + a.h; ++y) { const auto* line = dots + std::size_t((y - to.y) * std::int64_t(h) / to.h) * std::size_t(w) * 3;
        for (int x = a.x; x < a.x + a.w; ++x) { const auto* from = line + std::size_t((x - to.x) * std::int64_t(w) / to.w) * 3;
            auto* dot = &rgb[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 3]; for (int c = 0; c < 3; ++c) dot[c] = mix(dot[c], from[c], strength); } }
}
float Canvas::text(Letters& letters, float x, float y, float size, Colour colour, std::string_view text, int strength) {
    const int baseline = int(std::lround(y + size * 0.74f));
    for (std::size_t at = 0; at < text.size();) {
        const float whole = std::floor(x); const auto& s = letters.shape(next_letter(text, at), size, std::min(3, int((x - whole) * 4)));
        const int left = int(whole) + s.left, top = baseline + s.top;
        for (int v = std::max(0, -top); v < s.height && top + v < height; ++v) for (int u = std::max(0, -left); u < s.width && left + u < width; ++u) {
            const int cover = s.cover[std::size_t(v * s.width + u)] * strength / 255; if (!cover) continue;
            auto* dot = &rgb[(std::size_t(top + v) * std::size_t(width) + std::size_t(left + u)) * 3];
            dot[0] = mix(dot[0], colour.r, cover); dot[1] = mix(dot[1], colour.g, cover); dot[2] = mix(dot[2], colour.b, cover);
        }
        x += s.advance;
    }
    return x;
}

} // namespace ed::window
