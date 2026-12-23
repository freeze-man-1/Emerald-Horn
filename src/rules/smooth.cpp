#include "smooth.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace ed {
namespace {

using Dot = std::uint32_t;                                           // 0xBBGGRR
constexpr int border = 2;

// How different two colours look. Brightness counts most.
inline int difference(Dot a, Dot b) {
    const int r = int(a & 255) - int(b & 255), g = int(a >> 8 & 255) - int(b >> 8 & 255), l = int(a >> 16) - int(b >> 16);
    const int brightness = 5 * r + 9 * g + 2 * l;                    // sixteenths
    return (3 * std::abs(brightness) + 6 * std::abs(l * 16 - brightness) / 8 + std::abs(r * 16 - brightness)) >> 5;
}

// How the lower right corner is cut. The line starts in the middle of a side, or
// for flat and steep ones in the next corner.
enum Cut { none, slanted, flat, steep, both, cuts };
constexpr bool beyond(Cut cut, double x, double y) {
    const bool a = x + y > 1.5, b = x / 2 + y > 1, c = x + y / 2 > 1;
    return cut == slanted ? a : cut == flat ? a || b : cut == steep ? a || c : cut == both ? a || b || c : false;
}
// Which part of each small dot lies beyond the line, in 64ths.
using Shares = std::array<std::uint8_t, SmoothPicture::most * SmoothPicture::most>;
constexpr auto shares = [] {
    std::array<std::array<Shares, cuts>, SmoothPicture::most + 1> all{};
    for (int n = SmoothPicture::least; n <= SmoothPicture::most; ++n) for (int cut = slanted; cut < cuts; ++cut) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        int count = 0; for (int i = 0; i < 64; ++i) count += beyond(Cut(cut), (x + (i % 8 + 0.5) / 8) / n, (y + (i / 8 + 0.5) / 8) / n);
        all[std::size_t(n)][std::size_t(cut)][std::size_t(y * n + x)] = std::uint8_t(count);
    }
    return all;
}();

inline Dot mix(Dot from, Dot to, unsigned share) {
    const Dot rb = ((from & 0xFF00FF) * (64 - share) + (to & 0xFF00FF) * share) >> 6 & 0xFF00FF, g = ((from & 0xFF00) * (64 - share) + (to & 0xFF00) * share) >> 6 & 0xFF00;
    return rb | g;
}

// Looks at the corner between the neighbour at the `right` and the one `down`; -1
// turns the picture. `falls` and `rises` hold how different diagonal neighbours
// are, by the left one's place: down to the right, and up to the right from the row below.
//        B C          E is the dot, its corner at F and H is looked at.
//      D E F 2        If C, F, H, G belong together, a line runs along them and
//      G H I          E is on its other side.
//        2
using Differences = const std::uint16_t*;
template <int right, int down> struct Corner {
    // For a whole row at once: is there a line at this corner?
    static void find(const Dot* e, Differences falls, Differences rises, std::ptrdiff_t line, int width, std::uint8_t* found) {
        const std::ptrdiff_t below = down * line;
        // Between a dot and the one a step further along both ways, as seen from this corner.
        const Differences in = right == down ? falls - (right > 0 ? 0 : line + 1) : rises - (right > 0 ? line : 1);
        // Between a dot and the one a step back and a step on.
        const Differences across_it = right == down ? rises - (right > 0 ? 1 : line) : falls - (right > 0 ? line + 1 : 0);
        for (int i = 0; i < width; ++i) {
            const auto inward = [&](int x, int y) { return in[i + x * right + y * below]; };
            const auto sideways = [&](int x, int y) { return across_it[i + x * right + y * below]; };
            const auto along = std::uint16_t(sideways(1, -1) + sideways(0, 0) + sideways(1, 1) + sideways(2, 0) + 4 * sideways(1, 0));
            const auto across = std::uint16_t(inward(-1, 0) + inward(0, 1) + inward(1, 0) + inward(0, -1) + 4 * inward(0, 0));
            found[i] = std::uint8_t((along < across) & (e[i] != e[i + right]) & (e[i] != e[i + below]));
        }
    }
    // Which line, and the colour behind it.
    static Cut line_there(const Dot* e, std::ptrdiff_t line, Dot& colour) {
        const auto at = [&](int x, int y) { return e[x * right + y * down * line]; };
        const Dot E = e[0], F = at(1, 0), H = at(0, 1), B = at(0, -1), C = at(1, -1), D = at(-1, 0), G = at(-1, 1);
        // The corner of a box or of a letter stays a corner.
        const bool part_of_a_line = (F != B && F != C) || (H != D && H != G) || E == G || E == C;
        if (!part_of_a_line) return none;
        colour = difference(E, F) <= difference(E, H) ? F : H;
        const int to_g = difference(F, G), to_c = difference(H, C);
        const bool is_flat = 2 * to_g <= to_c && E != G && D != G, is_steep = to_g >= 2 * to_c && E != C && B != C;
        return is_flat && is_steep ? both : is_flat ? flat : is_steep ? steep : slanted;
    }
};

inline void put(std::uint8_t* to, Dot c) { to[0] = std::uint8_t(c); to[1] = std::uint8_t(c >> 8); to[2] = std::uint8_t(c >> 16); }
inline void put_quickly(std::uint8_t* to, Dot c) { std::memcpy(to, &c, 4); }      // and spoils the dot behind it

using Found = std::array<std::vector<std::uint8_t>, 4>;              // for the row being drawn, by corner
template <int n> void smooth_row(const Dot* e, std::ptrdiff_t line, int width, const Found& found, std::uint8_t* out) {
    const std::ptrdiff_t out_line = std::ptrdiff_t(width) * n * 3;
    std::array<Dot, std::size_t(n * n)> block;
    // Turns the shares, which are for the lower right corner.
    const auto cut = [&]<int right, int down>(Corner<right, down>, const Dot* dot) {
        Dot colour; const auto which = Corner<right, down>::line_there(dot, line, colour); if (which == none) return;
        const auto& share = shares[n][which];
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) if (const unsigned s = share[std::size_t(y * n + x)]) {
            auto& small = block[std::size_t((down > 0 ? y : n - 1 - y) * n + (right > 0 ? x : n - 1 - x))]; small = s == 64 ? colour : mix(small, colour, s); }
    };
    for (int column = 0; column < width; ++column, ++e, out += n * 3) {
        const auto i = std::size_t(column); const bool last = column + 1 == width;
        if (!(found[0][i] | found[1][i] | found[2][i] | found[3][i])) {
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) last ? put(out + y * out_line + x * 3, *e) : put_quickly(out + y * out_line + x * 3, *e);
            continue;
        }
        block.fill(*e);
        if (found[0][i]) cut(Corner<1, 1>{}, e);
        if (found[1][i]) cut(Corner<-1, 1>{}, e);
        if (found[2][i]) cut(Corner<1, -1>{}, e);
        if (found[3][i]) cut(Corner<-1, -1>{}, e);
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { const Dot c = block[std::size_t(y * n + x)]; last ? put(out + y * out_line + x * 3, c) : put_quickly(out + y * out_line + x * 3, c); }
    }
}

} // namespace

void SmoothPicture::draw_row(int y, std::uint8_t* out) {
    const std::ptrdiff_t line = width_ + 2 * border, start = (y + border) * line + border;
    const Dot* first = now_.data() + start; const std::uint16_t *falls = falls_.data() + start, *rises = rises_.data() + start;
    for (auto& f : found_) f.resize(std::size_t(width_));
    Corner<1, 1>::find(first, falls, rises, line, width_, found_[0].data()); Corner<-1, 1>::find(first, falls, rises, line, width_, found_[1].data());
    Corner<1, -1>::find(first, falls, rises, line, width_, found_[2].data()); Corner<-1, -1>::find(first, falls, rises, line, width_, found_[3].data());
    out += std::size_t(y) * std::size_t(scale_ * scale_) * std::size_t(width_) * 3;
    switch (scale_) {
    case 2: smooth_row<2>(first, line, width_, found_, out); break;
    case 3: smooth_row<3>(first, line, width_, found_, out); break;
    default: smooth_row<4>(first, line, width_, found_, out);
    }
}

void SmoothPicture::draw(std::span<const std::uint8_t> dots, int width, int height, int scale, std::vector<std::uint8_t>& out) {
    scale = std::clamp(scale, least, most); rows_drawn_ = 0;
    if (width < 1 || height < 1 || dots.size() < std::size_t(width) * std::size_t(height) * 3) { out.clear(); width_ = 0; return; }
    const auto size = std::size_t(width) * std::size_t(height) * std::size_t(scale * scale) * 3;
    const bool fresh = width != width_ || height != height_ || scale != scale_ || out.size() != size || drawn_into_ != out.data();
    const std::size_t line = std::size_t(width + 2 * border);
    width_ = width; height_ = height; scale_ = scale; std::swap(now_, before_);
    now_.resize(line * std::size_t(height + 2 * border));
    if (fresh) { before_.assign(now_.size(), 0); falls_.assign(now_.size(), 0); rises_ = falls_; out.resize(size); drawn_into_ = out.data(); }
    const auto row = [&](std::vector<Dot>& v, int y) { return v.data() + std::size_t(y + border) * line; };
    for (int y = 0; y < height; ++y) {
        auto* to = row(now_, y); const auto* from = dots.data() + std::size_t(y) * std::size_t(width) * 3;
        for (int x = 0; x < width; ++x, from += 3) to[x + border] = Dot(from[0] | from[1] << 8 | from[2] << 16);
        for (int i = 0; i < border; ++i) { to[i] = to[border]; to[width + border + i] = to[width + border - 1]; }      // the edge goes on
    }
    for (int i = 1; i <= border; ++i) { std::copy_n(row(now_, 0), line, row(now_, -i)); std::copy_n(row(now_, height - 1), line, row(now_, height - 1 + i)); }
    std::uint32_t changed = 0;                                       // bit i: the row i - 2 below this one
    const auto is_new = [&](int y) { return fresh || std::memcmp(row(now_, y), row(before_, y), line * sizeof(Dot)) != 0; };
    bool above = false;                                              // was the last row new?
    const auto look_at = [&](int y) {
        const bool here = is_new(y);
        if (y > -border && (here || above)) {                        // compare it with the row above
            const Dot *a = row(now_, y - 1), *b = row(now_, y); const auto at = std::size_t(y - 1 + border) * line;
            for (std::size_t x = 0; x + 1 < line; ++x) falls_[at + x] = std::uint16_t(difference(a[x], b[x + 1]));
            for (std::size_t x = 0; x + 1 < line; ++x) rises_[at + x] = std::uint16_t(difference(a[x + 1], b[x]));
        }
        above = here; changed = changed >> 1 | (here ? 16u : 0u);
    };
    for (int i = -border; i < border; ++i) look_at(i);
    for (int y = 0; y < height; ++y) {
        look_at(y + border);
        if (changed) { draw_row(y, out.data()); ++rows_drawn_; }
    }
}

} // namespace ed
