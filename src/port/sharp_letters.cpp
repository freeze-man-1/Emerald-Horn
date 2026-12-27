// Text from outlines. The game draws its letters into background tiles, and
// TextNotes remembers which letter went where. Here those letters are taken out of
// the finished picture, wherever the tiles are shown and still look as noted, and
// listed in a TextLayer. The window then draws them over the scaled picture in its
// own dots, so they are clean at any size and no filter blurs them.
//
// Whatever isn't sure stays as it was: a tile somebody else drew in, letters the
// font doesn't have, and every dot under a sprite.
#include "../rules/subtitles.hpp"
#include "renderer.hpp"
#include "language.hpp"
#include "battle_memory.hpp"
#include "pce/desktop_view.hpp"
#include "pce/port_render.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <tuple>
#include <unordered_map>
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

extern "C" const unsigned char ed_font_begin[], ed_font_end[];         // see window/font.cpp

namespace ed {
namespace {

using pce::TextLayer;
using Area = TextLayer::Area;

char32_t next_letter(std::string_view text, std::size_t& at) {
    const auto first = static_cast<unsigned char>(text[at++]); if (first < 0x80) return first;
    int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0; char32_t code = first & (0x3F >> more);
    while (more-- && at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) code = code << 6 | (static_cast<unsigned char>(text[at++]) & 0x3F);
    return code;
}

class Outlines : public pce::LetterPainter {
public:
    explicit Outlines(std::vector<unsigned char> own) : own_(std::move(own)) {
        ok_ = !own_.empty() && open(own_.data());
        if (!ok_) ok_ = open(ed_font_begin);
    }
    bool ok() const { return ok_; }

    bool paint(const TextLayer& layer, int width, int height, Area& used, std::vector<std::uint8_t>& rgba) override {
        if (!layer.width || !layer.height) return false;
        const double across = double(width) / layer.width, down = double(height) / layer.height;
        const auto edge = [](double at) { return int(std::ceil(at - 0.5)); };     // the first pixel whose middle is past it
        const auto pixels = [&](const Area& a) { const int x = edge(a.x * across), y = edge(a.y * down); return Area{x, y, edge((a.x + a.width) * across) - x, edge((a.y + a.height) * down) - y}; };
        int x0 = width, y0 = height, x1 = 0, y1 = 0;
        for (const auto& l : layer.letters) for (const auto& a : l.shown) { const auto p = pixels(a); x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x + p.width); y1 = std::max(y1, p.y + p.height); }
        x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, width); y1 = std::min(y1, height); if (x0 >= x1 || y0 >= y1) return false;
        used = {x0, y0, x1 - x0, y1 - y0}; rgba.assign(std::size_t(used.width) * std::size_t(used.height) * 4, 0);
        for (const auto& l : layer.letters) {
            const int glyph = stbtt_FindGlyphIndex(&font_, int(l.code)); if (!glyph) continue;
            const double em = l.full_width ? l.capital / em_height_ : l.capital / capital_;      // dots for a unit of the font
            int advance = 0, side = 0; stbtt_GetGlyphHMetrics(&font_, glyph, &advance, &side); const double natural = advance * em * l.narrow;
            const double squeeze = l.narrow * std::min(1.0, natural > 0 ? l.room / natural : 1.0);
            // The dots of the original begin at the left edge of the cell and leave the gap at the right.
            const double bearing = std::max(0, side) * em * squeeze, left = l.x + (l.room - advance * em * squeeze) / 2 - (l.full_width ? 0 : std::min(0.5, bearing));
            const double sx = em * squeeze * across, sy = em * down;
            // First the edge, as the same letter all around it, then the letter itself.
            static constexpr double around[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-0.7, -0.7}, {0.7, -0.7}, {-0.7, 0.7}, {0.7, 0.7}};
            for (int pass = l.edged ? -8 : 0; pass <= l.bold; ++pass) {
                const bool edge_pass = pass < 0; const std::uint8_t colour[3] = {edge_pass ? l.edge_r : l.r, edge_pass ? l.edge_g : l.g, edge_pass ? l.edge_b : l.b};
                const double at_x = (left + (edge_pass ? around[-1 - pass][0] : pass * 0.6)) * across, at_y = (l.baseline + (edge_pass ? around[-1 - pass][1] : 0)) * down;
                const auto& g = shape(glyph, sx, sy, at_x - std::floor(at_x), at_y - std::floor(at_y));
                const int gx = int(std::floor(at_x)) + g.left, gy = int(std::floor(at_y)) + g.top;
                for (const auto& a : l.shown) {
                    const auto p = pixels(a);
                    for (int y = std::max({p.y, gy, y0}); y < std::min({p.y + p.height, gy + g.height, y1}); ++y) for (int x = std::max({p.x, gx, x0}); x < std::min({p.x + p.width, gx + g.width, x1}); ++x) {
                        const auto cover = g.dots[std::size_t((y - gy) * g.width + x - gx)]; if (!cover) continue;
                        if (!layer.covered.empty() && layer.covered[std::size_t(std::min(int((y + 0.5) / down), int(layer.height) - 1)) * layer.width + std::size_t(std::min(int((x + 0.5) / across), int(layer.width) - 1))]) continue;
                        auto* to = &rgba[std::size_t((y - y0) * used.width + x - x0) * 4];
                        const int under = to[3] * (255 - cover) / 255, all = cover + under;      // laid over what is there
                        for (int c = 0; c < 3; ++c) to[c] = std::uint8_t((colour[c] * cover + to[c] * under + all / 2) / all);
                        to[3] = std::uint8_t(all);
                    }
                }
            }
        }
        return true;
    }

    float measure(std::string_view text, float size) override {
        double x = 0; const double em = size * line / em_height_;
        for (std::size_t at = 0; at < text.size();) { int advance = 0; stbtt_GetCodepointHMetrics(&font_, int(next_letter(text, at)), &advance, nullptr); x += advance * em; }
        return float(x);
    }
    void write(std::string_view text, float size, int& width, int& height, int& left, int& top, std::vector<std::uint8_t>& coverage) override {
        const int margin = int(size / 4) + 1; left = margin; top = margin;
        width = int(std::ceil(measure(text, size))) + 2 * margin; height = int(size * 1.35f) + 2 * margin; coverage.assign(std::size_t(width) * std::size_t(height), 0);
        const double em = size * line / em_height_, baseline = std::round(margin + size * 0.9); double x = margin;
        for (std::size_t at = 0; at < text.size();) {
            const int glyph = stbtt_FindGlyphIndex(&font_, int(next_letter(text, at))); int advance = 0; stbtt_GetGlyphHMetrics(&font_, glyph, &advance, nullptr);
            const auto& g = shape(glyph, em, em, x - std::floor(x), 0); const int gx = int(std::floor(x)) + g.left, gy = int(baseline) + g.top;
            for (int y = std::max(gy, 0); y < std::min(gy + g.height, height); ++y) for (int i = std::max(gx, 0); i < std::min(gx + g.width, width); ++i) { auto& to = coverage[std::size_t(y * width + i)]; to = std::max(to, g.dots[std::size_t((y - gy) * g.width + i - gx)]); }
            x += advance * em;
        }
    }

private:
    static constexpr double line = 1.2;                              // the font's square against the cell of 8 dots it has to fill
    struct Shape { int left = 0, top = 0, width = 0, height = 0; std::vector<std::uint8_t> dots; };
    std::vector<unsigned char> own_; stbtt_fontinfo font_{}; bool ok_ = false; double capital_ = 1, em_height_ = 1;
    std::map<std::tuple<int, int, int, int, int>, Shape> shapes_;

    bool open(const unsigned char* data) {
        const int at = stbtt_GetFontOffsetForIndex(data, 0); if (at < 0 || !stbtt_InitFont(&font_, data, at)) return false;
        int x0, y0, x1, y1; if (!stbtt_GetCodepointBox(&font_, 'H', &x0, &y0, &x1, &y1) || y1 <= 0) return false;
        capital_ = y1; em_height_ = 1.0 / stbtt_ScaleForMappingEmToPixels(&font_, 1.0f); return em_height_ > 0;
    }
    // Drawn once for each size, and at four places between two pixels each way.
    const Shape& shape(int glyph, double sx, double sy, double x, double y) {
        const int fx = std::min(int(x * 4), 3), fy = std::min(int(y * 4), 3); const std::tuple key{glyph, int(std::lround(sx * 262144)), int(std::lround(sy * 262144)), fx, fy};
        if (const auto it = shapes_.find(key); it != shapes_.end()) return it->second;
        if (shapes_.size() > 6000) shapes_.clear();
        Shape s; int x1 = 0, y1 = 0; stbtt_GetGlyphBitmapBoxSubpixel(&font_, glyph, float(sx), float(sy), fx / 4.0f, fy / 4.0f, &s.left, &s.top, &x1, &y1);
        s.width = std::clamp(x1 - s.left, 0, 2048); s.height = std::clamp(y1 - s.top, 0, 2048); s.dots.assign(std::size_t(s.width) * std::size_t(s.height), 0);
        if (!s.dots.empty()) stbtt_MakeGlyphBitmapSubpixel(&font_, s.dots.data(), s.width, s.height, s.width, float(sx), float(sy), fx / 4.0f, fy / 4.0f, glyph);
        return shapes_.emplace(key, std::move(s)).first->second;
    }
};

// The subtitles of films are sprites, white letters with a black edge. The picture
// behind them is put together again from the tiles and the other sprites.
void film_letters(const pce::FrameVideoState& video, const pce::VideoFrame& guest, const pce::VideoFrame& plain, const pce::VideoFrame& coloured, int left, TextLayer& layer, pce::VideoFrame& out) {
    struct Cell { int x, y; const SubtitleNotes::Cell* note; int address; }; std::vector<Cell> cells; std::array<std::uint16_t, 256> others{}; std::copy(video.satb.begin(), video.satb.end(), others.begin());
    int x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999; const int wide = int(guest.width), high = int(guest.height);
    for (std::size_t i = 0; i < 64; ++i) {
        const int y = (others[i * 4] & 0x3FF) - 64, x = (others[i * 4 + 1] & 0x3FF) - 32, address = (others[i * 4 + 2] & 0x7FE) << 5, look = others[i * 4 + 3], count = look & 0x100 ? 2 : 1;
        if (y <= -16 || y >= high || x <= -32 || x >= wide || look & 0xB800 || address + 128 > 0x8000) continue;
        bool ours = false;
        for (int c = 0; c < count; ++c) if (const auto* note = subtitle_notes.find(address + 64 * c, std::span(video.vram).subspan(std::size_t(address + 64 * c), 16)); note && !note->pieces.empty()) { cells.push_back({x + 16 * c, y, note, address + 64 * c}); ours = true; }
        if (!ours) continue;
        others[i * 4] = 0; x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 16 * count); y1 = std::max(y1, y + 16);
    }
    if (cells.empty()) return;
    x0 = std::max(x0 - 2, 0); y0 = std::max(y0 - 2, 0); x1 = std::min(x1 + 2, wide); y1 = std::min(y1 + 2, high); if (x0 >= x1 || y0 >= y1) return;
    const auto level = [](int v) { return std::uint8_t((v & 7) * 255 / 7); }; const int columns = 32 << std::min(video.vdc_registers[9] >> 4 & 3, 2), rows = video.vdc_registers[9] & 0x40 ? 64 : 32;
    const auto plane = pce::sample_port_sprites({.satb = others, .vram = video.vram, .width = unsigned(x1 - x0), .height = unsigned(y1 - y0), .x = x0, .y = y0, .mode = video.vdc_registers[9]});
    const auto behind = [&](int x, int y) -> std::array<std::uint8_t, 3> {
        const int by = video.line_scroll_y[std::size_t(y)] & (rows * 8 - 1), bx = (video.line_scroll_x[std::size_t(y)] + x) & (columns * 8 - 1); const auto place = video.vram[std::size_t((by >> 3) * columns + (bx >> 3)) & 0x7FFF];
        const auto at = std::size_t((place & 0x7FF) * 16 + (by & 7)); const int bit = 7 - (bx & 7), low = video.vram[at], more = video.vram[at + 8];
        const int dot = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (more >> bit & 1) << 2 | (more >> (bit + 8) & 1) << 3;
        const auto k = std::size_t((y - y0) * (x1 - x0) + x - x0); const auto sprite = plane.sprites[k];
        const auto c = video.palette[std::size_t(sprite && (plane.front[k] || !dot) ? sprite : dot ? (place >> 12) * 16 + dot : 0)]; return {level(c >> 3), level(c >> 6), level(c)};
    };
    // 1: an edge's dot, 2: a letter's
    std::vector<std::uint8_t> mine(std::size_t(x1 - x0) * std::size_t(y1 - y0), 0);
    for (const auto& c : cells) for (int j = 0; j < 16; ++j) for (int i = 0; i < 16; ++i) {
        const int x = c.x + i, y = c.y + j, bit = 15 - i; if (x < x0 || x >= x1 || y < y0 || y >= y1) continue; int dot = 0;
        for (int p = 0; p < 4; ++p) dot |= (video.vram[std::size_t(c.address + p * 16 + j)] >> bit & 1) << p;
        if (dot) mine[std::size_t((y - y0) * (x1 - x0) + x - x0)] = dot & 1 ? 2 : 1;
    }
    const auto at = [&](const pce::VideoFrame& f, int x, int y) { return &f.rgb[(std::size_t(y) * f.width + std::size_t(left + x)) * 3]; };
    int right = 0, wrong = 0; for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) if (!mine[std::size_t((y - y0) * (x1 - x0) + x - x0)]) { const auto c = behind(x, y); (std::equal(c.begin(), c.end(), at(plain, x, y)) ? right : wrong)++; }
    const bool known = wrong * 50 <= right;                          // otherwise the holes stay as dark as the edge
    std::unordered_map<std::uint32_t, std::uint32_t> changed; const bool same = &plain == &coloured || plain.rgb == coloured.rgb; const auto pack = [](const std::uint8_t* c) { return std::uint32_t(c[0]) << 16 | c[1] << 8 | c[2]; };
    if (known && !same) for (std::size_t i = 0; i + 2 < plain.rgb.size(); i += 3) changed[pack(&plain.rgb[i])] = pack(&coloured.rgb[i]);
    std::uint8_t body[3]{}, edge[3]{}; bool body_seen = false, edge_seen = false;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { const int m = mine[std::size_t((y - y0) * (x1 - x0) + x - x0)]; if (m == 2 && !body_seen) { std::copy_n(at(coloured, x, y), 3, body); body_seen = true; } if (m == 1 && !edge_seen) { std::copy_n(at(coloured, x, y), 3, edge); edge_seen = true; } }
    if (!body_seen || !edge_seen) return;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
        if (!mine[std::size_t((y - y0) * (x1 - x0) + x - x0)]) continue;
        auto* to = &out.rgb[(std::size_t(y) * out.width + std::size_t(left + x)) * 3]; if (!known) { std::copy_n(edge, 3, to); continue; }
        auto c = behind(x, y); if (!same) if (const auto it = changed.find(pack(c.data())); it != changed.end()) c = {std::uint8_t(it->second >> 16), std::uint8_t(it->second >> 8), std::uint8_t(it->second)};
        std::copy(c.begin(), c.end(), to);
    }
    std::map<std::tuple<int, int, int>, bool> there;                 // a letter over two cells is one letter
    for (const auto& c : cells) for (const auto& p : c.note->pieces) {
        const auto code = unicode_of({LetterName::normal, p.code, false, p.unicode}); if (!code || !there.emplace(std::tuple{c.x + p.x, c.y, int(p.code)}, true).second) continue;
        TextLayer::Letter l; l.code = code; l.x = float(left + c.x + p.x) + 0.6f; l.bold = true; l.baseline = float(c.y + 10); l.room = float(p.width); l.capital = 9; l.narrow = 0.80f; l.edged = true;
        l.r = body[0]; l.g = body[1]; l.b = body[2]; l.edge_r = edge[0]; l.edge_g = edge[1]; l.edge_b = edge[2];
        l.shown.push_back({left + c.x + p.x - 2, c.y - 2, p.width + 6, 16}); layer.letters.push_back(std::move(l));
    }
}

int dot_of(const Tile& t, int x, int y) { const int bit = 7 - x; return (t[std::size_t(y)] >> bit & 1) | (t[std::size_t(y)] >> (bit + 8) & 1) << 1 | (t[std::size_t(y + 8)] >> bit & 1) << 2 | (t[std::size_t(y + 8)] >> (bit + 8) & 1) << 3; }

} // namespace

std::shared_ptr<pce::LetterPainter> outline_letters(const std::filesystem::path& own) {
    std::vector<unsigned char> file;
    if (!own.empty()) { std::ifstream in(own, std::ios::binary); file.assign(std::istreambuf_iterator<char>(in), {}); }
    auto made = std::make_shared<Outlines>(std::move(file)); if (!made->ok()) return nullptr;
    return made;
}

std::shared_ptr<const pce::TextLayer> outline_explanation(const pce::VideoFrame& frame, unsigned guest_width, const Explanation& text) {
    static std::shared_ptr<const pce::TextLayer> last;
    auto now = std::make_shared<pce::TextLayer>(); if (frame.text) *now = *frame.text;
    now->width = frame.width; now->height = frame.height;
    const int left = (int(frame.width) - int(guest_width)) / 2, line_height = text.line_height(); const auto area = text.area(int(guest_width), int(frame.height)); const int top = area.y, first = text.text_y(int(frame.height));
    if (!text.boxed()) for (auto& l : now->letters) for (auto& a : l.shown) a.height = std::clamp(top - a.y, 0, a.height);       // what the strip lies on
    if (!text.boxed() && !now->covered.empty()) std::fill(now->covered.begin() + std::ptrdiff_t(std::max(top, 0)) * std::ptrdiff_t(now->width), now->covered.end(), std::uint8_t(0));      // nothing lies on the strip itself
    for (std::size_t n = 0; n < text.lines.size(); ++n) {
        int x = left + text.text_x(); bool name = text.lines[n].find("):") != std::string::npos;
        for (std::size_t i = 0; i < text.lines[n].size();) {
            const auto c = next_letter(text.lines[n], i);
            const int wide = text.letter(c).width;
            if (c != ' ') {
                pce::TextLayer::Letter l; l.code = c; l.x = float(x); l.room = float(wide); l.baseline = float(first + 8 + int(n) * line_height); l.capital = 7; l.narrow = 0.8f;
                if (name) { l.g = 219; l.b = 73; }
                l.shown.push_back({x - 2, top + 1, wide + 4, area.h - 1}); now->letters.push_back(std::move(l));
            }
            x += wide; if (c == ':') name = false;
        }
    }
    if (last && *last == *now) return last;
    return last = now;
}

// The Japanese version's own narrow letters, once they are in memory: digits, capitals
// and katakana, 12 rows each. They are told to the finder by their full-width codes.
static void learn_small_letters(const pce::DesktopFrameInput& input) {
    using namespace ed;
    static bool done = false; if (done) return;
    constexpr int digits = 0x69D5, kana = 0x6B90;
    const auto rows = [&](int at) { std::array<std::uint8_t, 12> r{}; for (std::size_t i = 0; i < 12; ++i) r[i] = input.peek(memory::in_code(0x6C, std::uint32_t(at) + std::uint32_t(i))).value_or(0); return r; };
    if (rows(digits + 12 * 17)[0] != 0x42 || rows(digits + 12 * 21)[0] != 0x40) return;      // H and L, or it isn't there yet
    // It comes from the disc in pieces: wait until all of it has stayed the same for a while.
    static std::vector<std::uint8_t> before; static int same = 0; std::vector<std::uint8_t> all;
    for (int i = 0; i < 87; ++i) { const auto r = rows(kana + 12 * i); all.insert(all.end(), r.begin(), r.end()); }
    if (all != before || rows(kana + 12 * 16)[2] != 0xFE) { before = std::move(all); same = 0; return; }      // row 2 of the A
    if (++same < 30) return;
    for (int i = 0; i < 36; ++i) letter_finder.learn_narrow(std::uint16_t(i < 10 ? 0x824F + i : 0x8260 + i - 10), rows(digits + 12 * i));
    static constexpr std::uint16_t order[] = {                       // as in the old one-byte katakana, then those with marks
        0x8142, 0x8175, 0x8176, 0x8141, 0x8145, 0x8392, 0x8340, 0x8342, 0x8344, 0x8346, 0x8348, 0x8383, 0x8385, 0x8387, 0x8362, 0x815B,
        0x8341, 0x8343, 0x8345, 0x8347, 0x8349, 0x834A, 0x834C, 0x834E, 0x8350, 0x8352, 0x8354, 0x8356, 0x8358, 0x835A, 0x835C, 0x835E, 0x8360, 0x8363, 0x8365, 0x8367,
        0x8369, 0x836A, 0x836B, 0x836C, 0x836D, 0x836E, 0x8371, 0x8374, 0x8377, 0x837A, 0x837D, 0x837E, 0x8380, 0x8381, 0x8382, 0x8384, 0x8386, 0x8388,
        0x8389, 0x838A, 0x838B, 0x838C, 0x838D, 0x838F, 0x8393,
        0x834B, 0x834D, 0x834F, 0x8351, 0x8353, 0x8355, 0x8357, 0x8359, 0x835B, 0x835D, 0x835F, 0x8361, 0x8364, 0x8366, 0x8368,
        0x836F, 0x8372, 0x8375, 0x8378, 0x837B, 0x8370, 0x8373, 0x8376, 0x8379, 0x837C, 0x8394};
    for (std::size_t i = 0; i < std::size(order); ++i) letter_finder.learn_narrow(order[i], rows(kana + 12 * int(i)));
    done = true;
}

const pce::VideoFrame& SharpLetters::of(const pce::DesktopFrameInput& input, const pce::VideoFrame& plain, const pce::VideoFrame& coloured, const TextNotes& notes, std::span<const std::uint16_t> memory) {
    const auto* video = input.video_state(); const auto& guest = input.guest;
    if (!video || coloured.pixel_scale != 1 || plain.width != coloured.width || plain.height != coloured.height || plain.width < guest.width || plain.height != guest.height || guest.height < 8) return coloured;
    const int width = int(plain.width), high = int(guest.height), wide = int(guest.width), left = (width - wide) / 2;
    const int columns = 32 << std::min(video->vdc_registers[9] >> 4 & 3, 2), rows = video->vdc_registers[9] & 0x40 ? 64 : 32;
    TextLayer layer; std::vector<std::uint8_t> what;                 // 1: a letter's dot that goes away, 2: something else lies on it
    bool any_covered = false; const auto level = [](int v) { return std::uint8_t((v & 7) * 255 / 7); };
    layer.width = plain.width; layer.height = plain.height;
    // The memory was noted at the picture's first line. Where text was written while the
    // picture was being drawn, the memory as it is now fits a row of tiles better.
    const auto fits = [&](std::span<const std::uint16_t> vram, int y, int lines, int by, int scroll) {
        int right = 0;
        for (int x = -(scroll & 7); x < wide; x += 8) {
            const auto place = vram[std::size_t((by >> 3) * columns + ((scroll + x) >> 3 & (columns - 1))) & 0x7FFF]; const auto tile = std::size_t(place & 0x7FF) * 16;
            for (int j = 0; j < lines; ++j) for (int i = std::max(0, -x); i < std::min(8, wide - x); ++i) {
                const int low = vram[tile + std::size_t((by & 7) + j)], more = vram[tile + std::size_t((by & 7) + j + 8)], bit = 7 - i;
                const int dot = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (more >> bit & 1) << 2 | (more >> (bit + 8) & 1) << 3;
                const auto c = video->palette[std::size_t(dot ? (place >> 12) * 16 + dot : 0)]; const auto* is = &plain.rgb[std::size_t((y + j) * width + left + x + i) * 3];
                right += is[0] == level(c >> 3) && is[1] == level(c >> 6) && is[2] == level(c);
            }
        }
        return right;
    };
    const auto changed = [&](int by, int scroll) {
        if (memory.size() != video->vram.size()) return false;
        for (int x = 0; x <= wide; x += 8) {
            const auto at = std::size_t((by >> 3) * columns + ((scroll + x) >> 3 & (columns - 1))) & 0x7FFF; if (memory[at] != video->vram[at]) return true;
            const auto tile = std::ptrdiff_t(memory[at] & 0x7FF) * 16; if (!std::equal(memory.begin() + tile, memory.begin() + tile + 16, video->vram.begin() + tile)) return true;
        }
        return false;
    };
    std::map<std::tuple<int, int, int, int, int>, std::size_t> known; // a letter over several tiles is one letter
    for (int y = 0, lines = 1; y < high; y += lines) {
        const auto at_y = std::size_t(y); const int by = video->line_scroll_y[at_y] & (rows * 8 - 1), top = by & 7, scroll = video->line_scroll_x[at_y];
        lines = 1; while (lines < 8 - top && y + lines < high && int(video->line_scroll_y[at_y + std::size_t(lines)] & (rows * 8 - 1)) == by + lines && video->line_scroll_x[at_y + std::size_t(lines)] == scroll) ++lines;
        if (!video->line_displayed[at_y]) continue;
        std::span<const std::uint16_t> vram = video->vram; if (changed(by, scroll) && fits(memory, y, lines, by, scroll) > fits(vram, y, lines, by, scroll)) vram = memory;
        for (int x = -(scroll & 7); x < wide; x += 8) {
            const int bx = (scroll + x) >> 3 & (columns - 1); const auto place = vram[std::size_t((by >> 3) * columns + bx) & 0x7FFF]; const int tile = place & 0xFFF; if (tile >= 0x800) continue;
            Tile now; std::copy_n(vram.begin() + tile * 16, 16, now.begin());
            const auto* note = notes.find(tile, now); if (!note) continue;
            const int set = place >> 12; if (what.empty()) { what.assign(std::size_t(width) * std::size_t(high), 0); }
            const Area area{left + std::max(x, 0), y, std::min(x + 8, wide) - std::max(x, 0), lines}; if (area.width <= 0) continue;
            const auto expected = [&](int dot) { return video->palette[std::size_t(dot ? set * 16 + dot : 0)]; };
            for (int j = 0; j < lines; ++j) for (int i = std::max(0, -x); i < std::min(8, wide - x); ++i) {
                const auto c = expected(dot_of(now, i, top + j)); const auto at = std::size_t((y + j) * width + left + x + i); const auto* is = &plain.rgb[at * 3];
                if (is[0] != level(c >> 3) || is[1] != level(c >> 6) || is[2] != level(c)) { what[at] = 2; any_covered = true; }
            }
            for (const auto& p : note->pieces) {
                const auto code = unicode_of(p.letter); if (!code || !p.number) continue;
                const int ink = 1 + 2 * p.number; const std::uint8_t* colour = nullptr;
                for (int j = 0; j < lines; ++j) for (int i = std::max({0, -x, p.x}); i < std::min({8, wide - x, p.x + p.width}); ++i) {
                    if (top + j < p.y || top + j >= p.y + p.height || dot_of(now, i, top + j) != ink) continue;
                    const auto at = std::size_t((y + j) * width + left + x + i); if (what[at] == 2) continue;
                    if (!colour) colour = &coloured.rgb[at * 3];
                    what[at] = 1;
                }
                const int cell_x = left + x + p.x, cell_y = y - top + p.y; const std::tuple key{cell_x, cell_y, int(p.letter.font), int(p.letter.code), int(p.number)};
                const auto [found, fresh] = known.emplace(key, layer.letters.size());
                if (fresh) {
                    TextLayer::Letter l; l.code = code; l.x = float(cell_x); l.room = float(p.width); l.bold = p.letter.bold;
                    switch (p.letter.font) {
                    case LetterName::normal: l.baseline = float(cell_y + 10); l.capital = 9; l.narrow = 0.80f; break;
                    case LetterName::narrow: l.baseline = float(cell_y + 10); l.capital = 9; l.narrow = 0.66f; break;
                    case LetterName::small: l.baseline = float(cell_y + 7); l.capital = 7; l.narrow = 0.95f; break;
                    case LetterName::tag: l.baseline = float(cell_y + 5); l.capital = 5; l.narrow = 0.95f; break;
                    case LetterName::full: l.full_width = true; l.capital = float(p.height); l.baseline = float(cell_y) + float(p.height) * 0.88f; break;
                    }
                    l.r = l.g = l.b = 0; layer.letters.push_back(std::move(l));
                }
                auto& l = layer.letters[found->second]; l.shown.push_back(area);
                if (p.letter.unicode && !top && p.y >= 0 && p.y < 3) { l.shown.back().y -= 3 - p.y; l.shown.back().height += 3 - p.y; }        // marks on capitals reach a little higher
                if (colour) { l.r = colour[0]; l.g = colour[1]; l.b = colour[2]; }
            }
        }
    }
    if (language::is_japanese()) learn_small_letters(input);
    if (letter_finder.knows_any()) {
        // Text without notes: every tile that is only paper and letters, as it was drawn.
        std::vector<std::uint8_t> ink(std::size_t(wide) * std::size_t(high), 0); if (what.empty()) what.assign(std::size_t(width) * std::size_t(high), 0);
        for (int y = 0; y < high; ++y) {
            if (!video->line_displayed[std::size_t(y)]) continue;
            const int by = video->line_scroll_y[std::size_t(y)] & (rows * 8 - 1), scroll = video->line_scroll_x[std::size_t(y)]; const auto vram = changed(by, scroll) ? memory : std::span<const std::uint16_t>(video->vram);
            for (int x = 0; x < wide; ++x) {
                const int bx = (scroll + x) & (columns * 8 - 1); const auto place = vram[std::size_t((by >> 3) * columns + (bx >> 3)) & 0x7FFF]; const auto at = std::size_t((place & 0x7FF) * 16 + (by & 7)); const int bit = 7 - (bx & 7), low = vram[at], more = vram[at + 8];
                const int dot = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (more >> bit & 1) << 2 | (more >> (bit + 8) & 1) << 3; if (dot < 3 || !(dot & 1)) continue;      // paper is 1, letters are 3 to 15
                const auto c = video->palette[std::size_t((place >> 12) * 16 + dot)]; const auto here = std::size_t(y * width + left + x); const auto* is = &plain.rgb[here * 3];
                if (what[here]) continue;
                ink[std::size_t(y * wide + x)] = is[0] == level(c >> 3) && is[1] == level(c >> 6) && is[2] == level(c) ? std::uint8_t(dot) : 0;
            }
        }
        if (ink != ink_ || wide != ink_width_) { found_ = letter_finder.find(ink, wide, high); ink_ = ink; ink_width_ = wide; }      // most pictures show the same words as the last
        for (const auto& f : found_) {
            const auto code = unicode_of({LetterName::full, f.code, false}); if (!code) continue;
            TextLayer::Letter l; l.code = code; l.x = float(left + f.x - f.cut); l.room = l.capital = float(f.height); l.baseline = float(f.y) + float(f.height) * 0.88f; l.full_width = true;
            if (f.narrow) {
                l.room = 8;
                if (code >= 0xFF10 && code <= 0xFF3A) { l.code = code - 0xFF10 + '0'; l.full_width = false; l.capital = 10.5f; l.baseline = float(f.y) + 11; }      // digits and capitals
            }
            l.shown.push_back({left + f.x - 1, f.y - 1, f.width + 2, f.height + 2});
            for (int j = 0; j < f.height; ++j) for (int i = 0; i < f.width; ++i) if (ink[std::size_t((f.y + j) * wide + f.x + i)]) { const auto at = std::size_t((f.y + j) * width + left + f.x + i); what[at] = 1; const auto* c = &coloured.rgb[at * 3]; l.r = c[0]; l.g = c[1]; l.b = c[2]; }
            layer.letters.push_back(std::move(l));
        }
    }
    // Letters of which not one dot was seen are gone, whatever the note says.
    std::erase_if(layer.letters, [](const auto& l) { return !l.edged && !l.r && !l.g && !l.b; });
    shown_ = coloured; shown_.text = nullptr;
    film_letters(*video, guest, plain, coloured, left, layer, shown_);
    if (layer.letters.empty()) { last_ = nullptr; return coloured; }
    if (what.empty()) what.assign(std::size_t(width) * std::size_t(high), 0);
    // The holes get the colour of the paper beside them.
    for (int y = 0; y < high; ++y) for (int x = left; x < left + wide; ++x) {
        const auto at = std::size_t(y * width + x); if (what[at] != 1) continue;
        const std::uint8_t* from = nullptr;
        for (int far = 1; far < 12 && !from; ++far) for (const auto& [dx, dy] : {std::pair{-far, 0}, {far, 0}, {0, -far}, {0, far}}) {
            const int nx = x + dx, ny = y + dy; if (nx < left || ny < 0 || nx >= left + wide || ny >= high || what[std::size_t(ny * width + nx)]) continue;
            from = &coloured.rgb[std::size_t(ny * width + nx) * 3]; break;
        }
        if (from) std::copy_n(from, 3, &shown_.rgb[at * 3]);
    }
    if (any_covered) { layer.covered.resize(what.size()); for (std::size_t i = 0; i < what.size(); ++i) layer.covered[i] = what[i] == 2; }
    if (!last_ || !(*last_ == layer)) last_ = std::make_shared<const TextLayer>(std::move(layer));
    shown_.text = last_;
    return shown_;
}

} // namespace ed
