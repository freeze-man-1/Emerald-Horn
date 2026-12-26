#include "pixel_styles.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace ed {
namespace {

constexpr int side = DotImage::square, nearby = 3;                    // nearby: how many dots away a corner can still change a square

// How different two colours look, 0 to about 380. Brightness counts most. Something and nothing differ more than any two colours.
inline int difference(Dot a, Dot b) {
    const int r = int(a & 255) - int(b & 255), g = int(a >> 8 & 255) - int(b >> 8 & 255), l = int(a >> 16 & 255) - int(b >> 16 & 255);
    const int brightness = 5 * r + 9 * g + 2 * l;                    // sixteenths
    const int colour = (3 * std::abs(brightness) + 6 * std::abs(l * 16 - brightness) / 8 + std::abs(r * 16 - brightness)) >> 5;
    return colour + 2 * std::abs(int(a >> 24) - int(b >> 24));
}
// `share` is in 64ths.
inline Dot mix(Dot from, Dot to, unsigned share) {
    const Dot rb = (((from & 0xFF00FF) * (64 - share) + (to & 0xFF00FF) * share + 0x200020) >> 6) & 0xFF00FF;
    const Dot ga = ((from >> 8 & 0xFF00FF) * (64 - share) + (to >> 8 & 0xFF00FF) * share + 0x200020) >> 6 & 0xFF00FF;
    return rb | ga << 8;
}
inline Dot half(Dot a, Dot b) { return (a & b) + ((a ^ b) >> 1 & 0x7F7F7F7F); }

// ---------------------------------------------------------------- squares, and finer steps

void sharp(const Dot* from, std::ptrdiff_t line, int width, int height, int n, Dot* to, std::ptrdiff_t to_line) {
    for (int y = 0; y < height; ++y, from += line, to += n * to_line) {
        for (int x = 0; x < width; ++x) std::fill_n(to + x * n, n, from[x]);
        for (int i = 1; i < n; ++i) std::copy_n(to, width * n, to + i * to_line);
    }
}

// If two neighbours that touch a corner are the same and the others aren't, the corner is
// theirs. Not if it is the corner of a box, which nothing continues: bricks and windows stay what they are.
inline bool goes_on(Dot E, Dot F, Dot B, Dot C, Dot D, Dot G) { return E == C || E == G || (F != B && F != C) || (F != D && F != G); }
void twice(const Dot* from, std::ptrdiff_t line, int width, int height, Dot* to, std::ptrdiff_t to_line) {
    for (int y = 0; y < height; ++y, from += line, to += 2 * to_line) for (int x = 0; x < width; ++x) {
        const Dot *e = from + x, E = *e, A = e[-line - 1], B = e[-line], C = e[-line + 1], D = e[-1], F = e[1], G = e[line - 1], H = e[line], I = e[line + 1]; const bool any = B != H && D != F; Dot* t = to + x * 2;
        t[0] = any && D == B && goes_on(E, D, H, G, F, C) ? D : E; t[1] = any && B == F && goes_on(E, F, H, I, D, A) ? F : E;
        t[to_line] = any && D == H && goes_on(E, D, B, A, F, I) ? D : E; t[to_line + 1] = any && H == F && goes_on(E, F, B, C, D, G) ? F : E;
    }
}
void three_times(const Dot* from, std::ptrdiff_t line, int width, int height, Dot* to, std::ptrdiff_t to_line) {
    for (int y = 0; y < height; ++y, from += line, to += 3 * to_line) for (int x = 0; x < width; ++x) {
        const Dot *e = from + x, E = *e, A = e[-line - 1], B = e[-line], C = e[-line + 1], D = e[-1], F = e[1], G = e[line - 1], H = e[line], I = e[line + 1];
        Dot *t = to + x * 3, *u = t + to_line, *v = u + to_line; t[0] = t[1] = t[2] = u[0] = u[1] = u[2] = v[0] = v[1] = v[2] = E;
        if (B == H || D == F) continue;
        const bool a = D == B && goes_on(E, D, H, G, F, C), b = B == F && goes_on(E, F, H, I, D, A), c = D == H && goes_on(E, D, B, A, F, I), d = H == F && goes_on(E, F, B, C, D, G);
        if (a) t[0] = D;
        if (b) t[2] = F;
        if (c) v[0] = D;
        if (d) v[2] = F;
        if ((a && E != C) || (b && E != A)) t[1] = B;
        if ((a && E != G) || (c && E != A)) u[0] = D;
        if ((b && E != I) || (d && E != C)) u[2] = F;
        if ((c && E != I) || (d && E != G)) v[1] = H;
    }
}
void clean_lines(const Dot* from, std::ptrdiff_t line, int width, int height, int n, Dot* to, std::ptrdiff_t to_line) {
    if (n == 2) return twice(from, line, width, height, to, to_line);
    if (n == 3) return three_times(from, line, width, height, to, to_line);
    std::array<Dot, std::size_t((side + 2) * (side + 2) * 4)> middle; const std::ptrdiff_t m = (width + 2) * 2;
    twice(from - line - 1, line, width + 2, height + 2, middle.data(), m); twice(middle.data() + 2 * m + 2, m, width * 2, height * 2, to, to_line);
}

// ---------------------------------------------------------------- slanted lines

// How the lower right corner is cut. The line starts in the middle of a side, or for flat
// and steep ones in the next corner. The last two are for corners that are none of a line's.
enum Cut { none, slanted, flat, steep, both, wide_arc, narrow_arc, cuts };
constexpr bool beyond(Cut cut, double x, double y) {
    const bool a = x + y > 1.5, b = x / 2 + y > 1, c = x + y / 2 > 1;
    switch (cut) {
    case slanted: return a; case flat: return a || b; case steep: return a || c; case both: return a || b || c;
    case wide_arc: return x * x + y * y > 1;
    case narrow_arc: return x > 0.5 && y > 0.5 && (x - 0.5) * (x - 0.5) + (y - 0.5) * (y - 0.5) > 0.25;
    default: return false;
    }
}
// Which part of each small dot lies beyond the line, in 64ths.
using Shares = std::array<std::uint8_t, most_scale * most_scale>;
constexpr auto shares = [] {
    std::array<std::array<Shares, cuts>, most_scale + 1> all{};
    for (int n = least_scale; n <= most_scale; ++n) for (int cut = slanted; cut < cuts; ++cut) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        int count = 0; for (int i = 0; i < 64; ++i) count += beyond(Cut(cut), (x + (i % 8 + 0.5) / 8) / n, (y + (i / 8 + 0.5) / 8) / n);
        all[std::size_t(n)][std::size_t(cut)][std::size_t(y * n + x)] = std::uint8_t(count);
    }
    return all;
}();

// How different diagonal neighbours are, by the left one's place: down to the right,
// and up to the right from the row below.
struct Slopes {
    static constexpr int margin = 2, line = side + 2 + 2 * margin; using List = std::array<std::uint16_t, std::size_t(line * line)>;
    List falls, rises;
    Slopes(const Dot* from, std::ptrdiff_t from_line, int width, int height) {
        for (int y = -margin; y < height + margin - 1; ++y) {
            const Dot *a = from + y * from_line - margin, *b = a + from_line; const auto at = std::size_t((y + margin) * line);
            for (int x = 0; x < width + 2 * margin - 1; ++x) { falls[at + std::size_t(x)] = std::uint16_t(difference(a[x], b[x + 1])); rises[at + std::size_t(x)] = std::uint16_t(difference(a[x + 1], b[x])); }
        }
    }
};

// Looks at the corner between the neighbour at the `right` and the one `down`; -1
// turns the picture.
//        B C          E is the dot, its corner at F and H is looked at.
//      D E F 2        If C, F, H, G belong together, a line runs along them and
//      G H I          E is on its other side.
//        2
template <int right, int down> struct Corner {
    static bool there(const Dot* e, std::ptrdiff_t line, const std::uint16_t* falls, const std::uint16_t* rises) {
        if (e[0] == e[right] || e[0] == e[down * line]) return false;
        constexpr std::ptrdiff_t below = down * Slopes::line;
        // Between a dot and the one a step further along both ways, as seen from this corner; and between one a step back and one a step on.
        const auto* in = right == down ? falls - (right > 0 ? 0 : Slopes::line + 1) : rises - (right > 0 ? Slopes::line : 1);
        const auto* across_it = right == down ? rises - (right > 0 ? 1 : Slopes::line) : falls - (right > 0 ? Slopes::line + 1 : 0);
        const auto inward = [&](int x, int y) { return int(in[x * right + y * below]); };
        const auto sideways = [&](int x, int y) { return int(across_it[x * right + y * below]); };
        return sideways(1, -1) + sideways(0, 0) + sideways(1, 1) + sideways(2, 0) + 4 * sideways(1, 0) < inward(-1, 0) + inward(0, 1) + inward(1, 0) + inward(0, -1) + 4 * inward(0, 0);
    }
    // The same without the tables, for single corners.
    static bool there(const Dot* e, std::ptrdiff_t line) {
        if (e[0] == e[right] || e[0] == e[down * line]) return false;
        const auto at = [&](int x, int y) { return e[x * right + y * down * line]; }; const auto inward = [&](int x, int y) { return difference(at(x, y), at(x + 1, y + 1)); }; const auto sideways = [&](int x, int y) { return difference(at(x, y), at(x - 1, y + 1)); };
        return sideways(1, -1) + sideways(0, 0) + sideways(1, 1) + sideways(2, 0) + 4 * sideways(1, 0) < inward(-1, 0) + inward(0, 1) + inward(1, 0) + inward(0, -1) + 4 * inward(0, 0);
    }
    // Which line, and the colour behind it.
    static Cut kind(const Dot* e, std::ptrdiff_t line, bool round, Dot& colour) {
        const auto at = [&](int x, int y) { return e[x * right + y * down * line]; };
        const Dot E = e[0], F = at(1, 0), H = at(0, 1), B = at(0, -1), C = at(1, -1), D = at(-1, 0), G = at(-1, 1);
        colour = difference(E, F) <= difference(E, H) ? F : H;
        // The corner of a box or of a letter stays a corner, if it isn't to be round.
        const bool part_of_a_line = (F != B && F != C) || (H != D && H != G) || E == G || E == C;
        if (!part_of_a_line) return !round ? none : B == E && D == E ? wide_arc : narrow_arc;
        const int to_g = difference(F, G), to_c = difference(H, C);
        const bool is_flat = 2 * to_g <= to_c && E != G && D != G, is_steep = to_g >= 2 * to_c && E != C && B != C;
        return is_flat && is_steep ? both : is_flat ? flat : is_steep ? steep : slanted;
    }
};

template <int n> void cut_corners(const Dot* from, std::ptrdiff_t line, int width, int height, bool round, Dot* to, std::ptrdiff_t to_line) {
    const Slopes slopes(from, line, width, height);
    for (int y = 0; y < height; ++y, from += line, to += n * to_line) for (int x = 0; x < width; ++x) {
        const Dot* e = from + x; Dot* block = to + x * n; const Dot E = *e;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) block[j * to_line + i] = E;
        if (E == e[-1] && E == e[1] && E == e[-line] && E == e[line]) continue;
        const auto at = std::size_t((y + Slopes::margin) * Slopes::line + x + Slopes::margin); const auto *falls = &slopes.falls[at], *rises = &slopes.rises[at];
        const auto look = [&]<int right, int down>(Corner<right, down>) {
            if (!Corner<right, down>::there(e, line, falls, rises)) return;
            Dot colour; const auto which = Corner<right, down>::kind(e, line, round, colour); if (which == none) return;
            const auto& share = shares[n][which];                    // for the lower right corner, turned here
            for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) if (const unsigned s = share[std::size_t(j * n + i)]) {
                auto& dot = block[(down > 0 ? j : n - 1 - j) * to_line + (right > 0 ? i : n - 1 - i)]; dot = s == 64 ? colour : mix(dot, colour, s); }
        };
        look(Corner<1, 1>{}); look(Corner<-1, 1>{}); look(Corner<1, -1>{}); look(Corner<-1, -1>{});
    }
}

// ---------------------------------------------------------------- long slopes

// A line that climbs one dot in many looks like a stair with long steps. Smoothing
// only the corner of a step leaves the stair; here the edge falls evenly from the
// middle of one step to the middle of the next. `far`: how many dots a step has, 3 to 8.
// The edge is half a dot deep at the corner and ends halfway along the step.
constexpr int longest = 8;
constexpr auto long_shares = [] {
    std::array<std::array<std::array<Shares, 4>, longest + 1>, most_scale + 1> all{};      // scale, length of the step, dots from the corner
    for (int n = least_scale; n <= most_scale; ++n) for (int far = 3; far <= longest; ++far) for (int k = 0; k < 4; ++k) for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        int count = 0; for (int i = 0; i < 64; ++i) { const double along = k + 1 - (x + (i % 8 + 0.5) / 8) / n; count += (y + (i / 8 + 0.5) / 8) / n > 0.5 + along / far; }
        all[std::size_t(n)][std::size_t(far)][std::size_t(k)][std::size_t(y * n + x)] = std::uint8_t(count);
    }
    return all;
}();
// How long the step is that ends at the dot `e`: `along` leads away from its corner, `out` across the edge.
// Not more than twice the next step, so that a box with a blunt corner doesn't lean.
int step_length(const Dot* e, std::ptrdiff_t along, std::ptrdiff_t out) {
    const int edge = difference(e[0], e[out]); const auto alike = [&](Dot a, Dot b) { return a == b || 3 * difference(a, b) < edge; };
    int next = 0; while (next < 4 && alike(e[-(next + 1) * along - out], e[0]) && alike(e[-(next + 1) * along], e[out])) ++next;
    const int most = std::min(longest, 2 * next); int length = 1; while (length < most && alike(e[length * along], e[0]) && alike(e[length * along + out], e[out])) ++length;
    return length;
}
template <int n> void long_slopes(const Dot* from, std::ptrdiff_t line, int width, int height, Dot* to, std::ptrdiff_t to_line) {
    const Slopes slopes(from, line, width, height);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) for (int j = 0; j < n; ++j) std::fill_n(to + (y * n + j) * to_line + x * n, n, from[y * line + x]);
    // Corners outside the square count too: their steps lead into it. Always in the same order, so that squares fit together.
    for (int y = -nearby; y < height + nearby; ++y) for (int x = -nearby; x < width + nearby; ++x) {
        const int above = std::max(-y, y - height + 1), aside = std::max(-x, x - width + 1); if (above > 0 && aside > 0) continue;
        const Dot *e = from + y * line + x, E = *e; if ((E == e[-1] && E == e[1]) || (E == e[-line] && E == e[line])) continue;
        const auto look = [&]<int right, int down>(Corner<right, down>) {
            if (E == e[right] || E == e[down * line]) return;
            using Here = Corner<right, down>; Dot colour; Cut which; int far = 0;
            if (aside > 0 || above > 0) {
                if (aside > 0 ? (x < 0) == (right > 0) : (y < 0) == (down > 0)) return;      // its step leads away
                far = aside > 0 ? step_length(e, -right, down * line) : step_length(e, -down * line, right);
                if (far <= 2 * std::max(aside, above) || !Here::there(e, line) || Here::kind(e, line, false, colour) != (aside > 0 ? flat : steep)) return;
                which = aside > 0 ? flat : steep;
            } else {
                const auto at = std::size_t((y + Slopes::margin) * Slopes::line + x + Slopes::margin); if (!Here::there(e, line, &slopes.falls[at], &slopes.rises[at])) return;
                which = Here::kind(e, line, false, colour); if (which == none) return;
                far = which == flat ? step_length(e, -right, down * line) : which == steep ? step_length(e, -down * line, right) : 0;
            }
            const auto put = [&](int px, int py, const Shares& share, Dot over, bool turned) {
                if (px < 0 || px >= width || py < 0 || py >= height) return;
                Dot* block = to + py * n * to_line + px * n;
                for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) if (const unsigned s = share[std::size_t(turned ? i * n + j : j * n + i)]) {
                    auto& dot = block[(down > 0 ? j : n - 1 - j) * to_line + (right > 0 ? i : n - 1 - i)]; dot = s == 64 ? over : mix(dot, over, s); }
            };
            if (far < 3) return put(x, y, shares[n][which], colour, false);
            for (int k = 0; 2 * k < far; ++k) {
                const auto& share = long_shares[n][std::size_t(far)][std::size_t(k)];
                if (which == flat) put(x - k * right, y, share, e[-k * right + down * line], false);
                else put(x, y - k * down, share, e[-k * down * line + right], true);
            }
        };
        look(Corner<1, 1>{}); look(Corner<-1, 1>{}); look(Corner<1, -1>{}); look(Corner<-1, -1>{});
    }
}
// Every small dot takes a little from those beside it, so that no edge is quite hard.
template <int n> void soften(const Dot* from, std::ptrdiff_t line, int width, int height, Dot* to, std::ptrdiff_t to_line) {
    constexpr unsigned beside = n == 2 ? 1 : 2, own = 8 - 2 * beside;        // eighths, each way
    std::array<Dot, std::size_t((side + 2) * n * side * n)> across;
    for (int y = -1; y <= height; ++y) for (int x = 0; x < width; ++x) {
        const Dot a = from[y * line + x - 1], b = from[y * line + x], c = from[y * line + x + 1];
        const Dot rb = ((a & 0xFF00FF) * beside + (b & 0xFF00FF) * own + (c & 0xFF00FF) * beside + 0x40004) >> 3 & 0xFF00FF, ga = ((a >> 8 & 0xFF00FF) * beside + (b >> 8 & 0xFF00FF) * own + (c >> 8 & 0xFF00FF) * beside + 0x40004) >> 3 & 0xFF00FF;
        across[std::size_t((y + 1) * side * n + x)] = rb | ga << 8;
    }
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        const Dot *m = &across[std::size_t((y + 1) * side * n + x)], a = m[-side * n], b = m[0], c = m[side * n];
        const Dot rb = ((a & 0xFF00FF) * beside + (b & 0xFF00FF) * own + (c & 0xFF00FF) * beside + 0x40004) >> 3 & 0xFF00FF, ga = ((a >> 8 & 0xFF00FF) * beside + (b >> 8 & 0xFF00FF) * own + (c >> 8 & 0xFF00FF) * beside + 0x40004) >> 3 & 0xFF00FF;
        to[y * to_line + x] = rb | ga << 8;
    }
}
template <int n> void rounded(const Dot* from, std::ptrdiff_t line, int width, int height, Dot* to, std::ptrdiff_t to_line) {
    constexpr std::ptrdiff_t m = (side + 2) * n; std::array<Dot, std::size_t(m * m)> middle;
    cut_corners<n>(from - line - 1, line, width + 2, height + 2, true, middle.data(), m); soften<n>(middle.data() + n * m + n, m, width * n, height * n, to, to_line);
}
void cut_corners(const Dot* from, std::ptrdiff_t line, int width, int height, int n, bool round, Dot* to, std::ptrdiff_t to_line) {
    switch (n) {
    case 2: return cut_corners<2>(from, line, width, height, round, to, to_line);
    case 3: return cut_corners<3>(from, line, width, height, round, to, to_line);
    default: return cut_corners<4>(from, line, width, height, round, to, to_line);
    }
}

// ---------------------------------------------------------------- as if painted

// The machine had few colours, so artists mixed two by setting them like a chess
// board, or in lines. Where that is what a dot belongs to, it gets the mixture.
Dot without_pattern(const Dot* e, std::ptrdiff_t line) {
    const Dot E = *e, B = e[-line], D = e[-1], F = e[1], H = e[line];
    if (E == B || E == D || E == F || E == H) {
        // Lines, one dot wide each: only colours that are not far apart, and only when there are several.
        const auto lines = [&](std::ptrdiff_t step, std::ptrdiff_t along) { const Dot o = e[step];
            return o != E && e[-step] == o && e[2 * step] == E && e[-2 * step] == E && e[along] == E && e[-along] == E && e[step + along] == o && e[step - along] == o && difference(E, o) < 70; };
        return lines(1, line) ? half(E, F) : lines(line, 1) ? half(E, H) : E;
    }
    const int corners = (e[-line - 1] == E) + (e[-line + 1] == E) + (e[line - 1] == E) + (e[line + 1] == E);
    // In the middle of it all four neighbours are the other colour; at its edge one may be missing.
    const Dot o = B == H || B == D || B == F ? B : D; const int others = (B == o) + (D == o) + (F == o) + (H == o);
    if (others == 4 && corners >= 2) return half(E, o);
    if (others == 3 && corners >= 2) {
        // The other colour must be part of the board as well: beyond a neighbour comes this colour again.
        const int again = (B == o && e[-2 * line] == E) + (H == o && e[2 * line] == E) + (D == o && e[-2] == E) + (F == o && e[2] == E);
        if (again >= 2) return half(E, o);
    }
    return E;
}

// For each small dot, which three neighbours are the nearest (0 to 8, row by row), and how much each counts, in 64ths.
struct Nearest { std::uint8_t across, down, both; std::uint8_t own, of_across, of_down, of_both; };
constexpr auto nearest = [] {
    std::array<std::array<Nearest, most_scale * most_scale>, most_scale + 1> all{};
    for (int n = least_scale; n <= most_scale; ++n) for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
        const int right = 2 * i + 1 - n, down = 2 * j + 1 - n, dx = right < 0 ? -1 : 1, dy = down < 0 ? -1 : 1, wx = right * dx, wy = down * dy, whole = 4 * n * n;      // of 2n
        const int a = wx * (2 * n - wy) * 64 / whole, b = (2 * n - wx) * wy * 64 / whole, c = wx * wy * 64 / whole;
        all[std::size_t(n)][std::size_t(j * n + i)] = {std::uint8_t(4 + dx), std::uint8_t(4 + 3 * dy), std::uint8_t(4 + 3 * dy + dx), std::uint8_t(64 - a - b - c), std::uint8_t(a), std::uint8_t(b), std::uint8_t(c)};
    }
    return all;
}();

// How much of a neighbour's colour flows into a dot, 0 to 64: all if they are alike, nothing across an outline.
inline int flow(int d) { return d <= 40 ? 64 : d >= 104 ? 0 : 104 - d; }

template <int n> void painted(const Dot* from, std::ptrdiff_t from_line, int width, int height, Dot* out, std::ptrdiff_t out_line) {
    from -= from_line + 1; width += 2; height += 2;                  // one more all around, for the softening
    constexpr int margin = 2; constexpr std::ptrdiff_t line = side + 2 + 2 * margin, to_line = (side + 2) * n; std::array<Dot, std::size_t(line * line)> plain; std::array<Dot, std::size_t(to_line * to_line)> middle; Dot* to = middle.data();
    for (int y = -margin; y < height + margin; ++y) for (int x = -margin; x < width + margin; ++x) plain[std::size_t((y + margin) * line + x + margin)] = without_pattern(from + y * from_line + x, from_line);
    const Dot* first = plain.data() + margin * line + margin; cut_corners<n>(first, line, width, height, false, to, to_line);
    // How different every dot is from the one at its right, below it and the two diagonal ones; the arrays begin one dot before the first.
    std::array<std::uint16_t, std::size_t(line * line)> rights, downs, falls, rises;
    for (int y = -1; y <= height; ++y) {
        const Dot *a = first + y * line - 1, *b = a + line; const auto at = std::size_t((y + 1) * line);
        for (int x = 0; x < width + 2; ++x) {
            const auto i = at + std::size_t(x); rights[i] = std::uint16_t(difference(a[x], a[x + 1])); if (y == height) continue;
            downs[i] = std::uint16_t(difference(a[x], b[x])); falls[i] = std::uint16_t(difference(a[x], b[x + 1])); rises[i] = std::uint16_t(difference(a[x + 1], b[x]));
        }
    }
    // Then every small dot is mixed with the three nearest dots, as far as they are alike.
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        const Dot *e = first + y * line + x, E = *e; if (E < solid) continue;
        std::array<Dot, 9> beside; beside.fill(E); bool any = false; const auto at = std::size_t((y + 1) * line + x + 1);
        const auto look = [&](std::size_t k, std::ptrdiff_t step, int d) { const Dot o = e[step]; if (o != E && d < 104) { beside[k] = mix(E, o, unsigned(flow(d))); any = true; } };
        look(0, -line - 1, falls[at - line - 1]); look(1, -line, downs[at - line]); look(2, -line + 1, rises[at - line]); look(3, -1, rights[at - 1]);
        look(5, 1, rights[at]); look(6, line - 1, rises[at - 1]); look(7, line, downs[at]); look(8, line + 1, falls[at]);
        if (!any) continue;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
            Dot& dot = to[(y * n + j) * to_line + x * n + i]; if (dot != E) continue;      // beyond a line
            const auto& w = nearest[n][std::size_t(j * n + i)]; const Dot a = beside[w.across], b = beside[w.down], c = beside[w.both];
            const auto sum = [&](int shift) { return ((E >> shift & 0xFF00FF) * w.own + (a >> shift & 0xFF00FF) * w.of_across + (b >> shift & 0xFF00FF) * w.of_down + (c >> shift & 0xFF00FF) * w.of_both + 0x200020) >> 6 & 0xFF00FF; };
            dot = sum(0) | sum(8) << 8;
        }
    }
    soften<n>(to + n * to_line + n, to_line, (width - 2) * n, (height - 2) * n, out, out_line);
}

constexpr int reach_of(PixelStyle style) { return style == PixelStyle::sharp ? 0 : style == PixelStyle::long_slopes ? DotImage::reach : style == PixelStyle::painted ? 5 : style == PixelStyle::rounded ? 3 : 2; }

void scale_square(const Dot* from, std::ptrdiff_t line, int width, int height, int n, PixelStyle style, Dot* to, std::ptrdiff_t to_line) {
    switch (style) {
    case PixelStyle::clean_lines: return clean_lines(from, line, width, height, n, to, to_line);
    case PixelStyle::smooth_edges: return cut_corners(from, line, width, height, n, false, to, to_line);
    case PixelStyle::rounded: return n == 2 ? rounded<2>(from, line, width, height, to, to_line) : n == 3 ? rounded<3>(from, line, width, height, to, to_line) : rounded<4>(from, line, width, height, to, to_line);
    case PixelStyle::painted: return n == 2 ? painted<2>(from, line, width, height, to, to_line) : n == 3 ? painted<3>(from, line, width, height, to, to_line) : painted<4>(from, line, width, height, to, to_line);
    case PixelStyle::long_slopes: return n == 2 ? long_slopes<2>(from, line, width, height, to, to_line) : n == 3 ? long_slopes<3>(from, line, width, height, to, to_line) : long_slopes<4>(from, line, width, height, to, to_line);
    default: return sharp(from, line, width, height, n, to, to_line);
    }
}

} // namespace

void DotImage::extend() {
    if (width < 1 || height < 1) return;
    for (int y = 0; y < height; ++y) { Dot* r = row(y); std::fill_n(r - border, border, r[0]); std::fill_n(r + width, border, r[width - 1]); }
    for (int i = 1; i <= border; ++i) { std::copy_n(row(0) - border, line(), row(-i) - border); std::copy_n(row(height - 1) - border, line(), row(height - 1 + i) - border); }
}

void scale_dots(const Dot* from, std::ptrdiff_t line, int width, int height, int scale, PixelStyle style, Dot* to, std::ptrdiff_t to_line) {
    scale = std::clamp(scale, least_scale, most_scale);
    for (int y = 0; y < height; y += side) for (int x = 0; x < width; x += side)
        scale_square(from + y * line + x, line, std::min(side, width - x), std::min(side, height - y), scale, style, to + y * scale * to_line + x * scale, to_line);
}

// ---------------------------------------------------------------- the store of squares

LayerPainter::Entry* LayerPainter::Store::find(std::uint64_t key) {
    for (auto at = std::size_t(key >> 40); ; ++at) { auto& e = entries[at % table]; if (e.key == key) return &e; if (!e.key) return nullptr; }
}
LayerPainter::Entry* LayerPainter::Store::add(std::uint64_t key) {
    auto at = std::size_t(key >> 40); while (entries[at % table].key) ++at;
    auto& e = entries[at % table]; e = {key, used++, empty}; return &e;
}
void LayerPainter::Store::clear() { if (used) std::fill(entries.begin(), entries.end(), Entry{}); used = 0; }

void LayerPainter::choose(PixelStyle style, int scale) {
    if (style >= PixelStyle::count) style = PixelStyle::sharp;
    scale = std::clamp(scale, least_scale, most_scale); if (style == style_ && scale == scale_) return;
    if (scale != scale_) { now_.pieces.clear(); before_.pieces.clear(); }
    style_ = style; scale_ = scale; now_.clear(); before_.clear();
}

const LayerPainter::Entry& LayerPainter::square(const Dot* from, std::ptrdiff_t line, const Dot*& dots) {
    // A number made of all that the style looks at.
    const int around = reach_of(style_), across = side + 2 * around; std::uint64_t key = 0x9E3779B97F4A7C15u;
    for (int y = -around; y < side + around; ++y) for (int x = 0; x < across; x += 2) {
        std::uint64_t two; std::memcpy(&two, from + y * line - around + x, 8); key = (key ^ two) * 0xD6E8FEB86659FD93u; key ^= key >> 32;
    }
    key += !key; ++counts.squares;
    const int wide = side * scale_, size = wide * wide;
    if (const auto* e = now_.find(key)) { dots = now_.dots(e->place, size); return *e; }
    if (now_.used == Store::most) { std::swap(now_, before_); now_.clear(); }
    auto* e = now_.add(key); while (now_.pieces.size() * Store::in_a_piece <= std::size_t(e->place)) now_.pieces.push_back(std::make_unique<Dot[]>(std::size_t(size) * Store::in_a_piece));
    Dot* to = now_.dots(e->place, size); dots = to;
    if (const auto* old = before_.find(key)) { e->kind = old->kind; std::copy_n(before_.dots(old->place, size), size, to); return *e; }
    ++counts.made; scale_square(from, line, side, side, scale_, style_, to, wide);
    Dot all = solid, any = 0; for (int i = 0; i < size; ++i) { all &= to[i]; any |= to[i]; }
    e->kind = !any ? empty : (all & solid) == solid ? full : mixed;
    if (e->kind == full) {                                           // kept as it is needed: three bytes for each
        auto* bytes = reinterpret_cast<std::uint8_t*>(to);
        for (int i = 0; i < size; ++i) { const Dot c = to[i]; bytes[i * 3] = std::uint8_t(c); bytes[i * 3 + 1] = std::uint8_t(c >> 8); bytes[i * 3 + 2] = std::uint8_t(c >> 16); }
    }
    return *e;
}

void LayerPainter::draw(const DotImage& image, int first_x, int first_y, int x, int y, const Canvas& canvas) {
    const int n = scale_, wide = side * n; if (!n || image.width < 1 || image.height < 1) return;
    const auto back = [](int first) { const int m = first % side; return m > 0 ? m - side : m; };
    for (int by = back(first_y); by < image.height; by += side) {
        const int top = y + by * n, y0 = std::max({0, -top, -by * n}), y1 = std::min({wide, canvas.height - top, (image.height - by) * n}); if (y0 >= y1) continue;
        for (int bx = back(first_x); bx < image.width; bx += side) {
            const int left = x + bx * n, x0 = std::max({0, -left, -bx * n}), x1 = std::min({wide, canvas.width - left, (image.width - bx) * n}); if (x0 >= x1) continue;
            const Dot* dots; const auto kind = square(image.row(by) + bx, image.line(), dots).kind; if (kind == empty) continue;
            std::uint8_t* to = canvas.rgb + (std::ptrdiff_t(top + y0) * canvas.width + left + x0) * 3; const auto to_line = std::ptrdiff_t(canvas.width) * 3;
            if (kind == full) {
                const auto* from = reinterpret_cast<const std::uint8_t*>(dots) + (y0 * wide + x0) * 3;
                for (int j = y0; j < y1; ++j, to += to_line, from += wide * 3) std::memcpy(to, from, std::size_t(x1 - x0) * 3);
                continue;
            }
            const Dot* from = dots + y0 * wide;
            for (int j = y0; j < y1; ++j, to += to_line, from += wide) {
                auto* t = to;
                for (int i = x0; i < x1; ++i, t += 3) {
                    const Dot c = from[i]; const unsigned a = c >> 24; if (!a) continue;
                    if (a == 255) { t[0] = std::uint8_t(c); t[1] = std::uint8_t(c >> 8); t[2] = std::uint8_t(c >> 16); continue; }
                    const auto under = [&](unsigned v) { v = v * (255 - a) + 128; return (v + (v >> 8)) >> 8; };
                    for (int k = 0; k < 3; ++k) t[k] = std::uint8_t(std::min(255u, (c >> 8 * k & 255) + under(t[k])));
                }
            }
        }
    }
}

} // namespace ed
