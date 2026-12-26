#include "area_atlas.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>
#include <tuple>

namespace ed::atlas {
namespace {
constexpr Colour gold{255, 207, 74}, dark{10, 13, 36}, white{255, 255, 255}, red{255, 90, 77}, grey{180, 189, 221}, green{109, 255, 146};
}

void keep_reachable(Plan& plan, std::vector<std::pair<int, int>> next) {
    std::vector<bool> reached(plan.floor.size());
    const auto go = [&](int x, int y) { if (!plan.walkable(x, y)) return; const auto at = std::size_t(y * plan.width + x); if (!reached[at]) { reached[at] = true; next.push_back({x, y}); } };
    auto start = std::move(next); next.clear();
    for (const auto& [x, y] : start) go(x, y);
    while (!next.empty()) { const auto [x, y] = next.back(); next.pop_back(); go(x - 1, y); go(x + 1, y); go(x, y - 1); go(x, y + 1); }
    plan.floor = std::move(reached);
}

void fill_specks(Plan& plan, int most) {
    std::vector<bool> looked(plan.floor.size()); std::vector<std::pair<int, int>> one;
    for (int y = 0; y < plan.height; ++y) for (int x = 0; x < plan.width; ++x) {
        one.clear(); bool edge = false;
        const auto add = [&](int u, int v) {
            if (u < 0 || v < 0 || u >= plan.width || v >= plan.height) { edge = true; return; }
            const auto at = std::size_t(v * plan.width + u); if (!plan.floor[at] && !looked[at]) { looked[at] = true; one.push_back({u, v}); }
        };
        if (plan.floor[std::size_t(y * plan.width + x)]) continue;
        add(x, y);
        for (std::size_t i = 0; i < one.size(); ++i) { const auto [u, v] = one[i]; add(u - 1, v); add(u + 1, v); add(u, v - 1); add(u, v + 1); }
        if (!edge && !one.empty() && int(one.size()) <= most) for (const auto& [u, v] : one) plan.floor[std::size_t(v * plan.width + u)] = true;
    }
}

// ---------------------------------------------------------------- the file
//   plan 0d 1f 96 64 <a hexadecimal digit for four tiles, a row of equal digits as digit*count,>
//   chest <x> <y> <open>      of the plan above
//   way <x> <y> <area> <room>
void Book::write(std::ostream& out) const {
    out << "# Maps of the places you have been to. Delete this file to begin again.\n";
    for (const auto& [at, p] : plans) {
        out << "plan " << std::hex << at.first << ' ' << at.second << std::dec << ' ' << p.width << ' ' << p.height << ' ';
        char last = 0; int count = 0;
        const auto flush = [&] { if (count) { out << last; if (count > 1) out << '*' << count << ','; } };
        for (std::size_t i = 0; i < p.floor.size(); i += 4) {
            int d = 0; for (std::size_t k = 0; k < 4; ++k) d = d * 2 + (i + k < p.floor.size() && p.floor[i + k]);
            const char c = "0123456789abcdef"[d]; if (c == last) ++count; else { flush(); last = c; count = 1; }
        }
        flush(); out << '\n';
        for (const auto& c : p.chests) out << "chest " << c.x << ' ' << c.y << ' ' << c.open << '\n';
        for (const auto& w : p.ways) out << "way " << w.x << ' ' << w.y << ' ' << std::hex << w.area << ' ' << w.room << std::dec << '\n';
    }
}
void Book::read(std::istream& in) {
    plans.clear(); Plan* now = nullptr;
    for (std::string line; std::getline(in, line);) {
        std::istringstream text(line); std::string kind; text >> kind;
        if (kind == "plan") {
            now = nullptr; int area = 0, room = 0; Plan p; std::string packed;
            if (!(text >> std::hex >> area >> room >> std::dec >> p.width >> p.height >> packed) || area < 0 || area > 255 || room < 0 || room > 255 || p.width < 1 || p.height < 1 || p.width > 2032 || p.height > 2032) continue;
            const auto size = std::size_t(p.width) * std::size_t(p.height); bool good = true;
            for (std::size_t i = 0; good && i < packed.size();) {
                const char c = packed[i++]; const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (d < 0) { good = false; break; }
                std::size_t count = 1;
                if (i < packed.size() && packed[i] == '*') { count = 0; for (++i; i < packed.size() && packed[i] >= '0' && packed[i] <= '9' && count <= size; ++i) count = count * 10 + std::size_t(packed[i] - '0'); if (i >= packed.size() || packed[i++] != ',') good = false; }
                if (count > size / 4 + 1 - std::min(size / 4 + 1, p.floor.size() / 4)) good = false;
                for (std::size_t n = 0; good && n < count; ++n) for (int k = 3; k >= 0; --k) p.floor.push_back(d >> k & 1);
            }
            if (!good || p.floor.size() < size || p.floor.size() >= size + 4) continue;
            p.floor.resize(size); now = &(plans[{area, room}] = std::move(p));
        } else if (kind == "chest" && now) { Chest c; if (text >> c.x >> c.y >> c.open) now->chests.push_back(c); }
        else if (kind == "way" && now) { Way w; if (text >> w.x >> w.y >> std::hex >> w.area >> w.room) now->ways.push_back(w); }
    }
}

// ---------------------------------------------------------------- drawing

void Layer::put(int x, int y, Colour c, int cover) {
    if (x < 0 || y < 0 || x >= width || y >= height || cover <= 0) return;
    auto* p = &rgba[(std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4]; cover = std::min(cover, 255);
    const int under = p[3] * (255 - cover) / 255, all = cover + under; const std::uint8_t to[3] = {c.r, c.g, c.b};
    for (int i = 0; i < 3; ++i) p[i] = std::uint8_t((to[i] * cover + p[i] * under) / all);
    p[3] = std::uint8_t(all);
}
void Layer::fill(Area a, Colour c, int cover) { for (int y = std::max(a.y, 0); y < std::min(a.y + a.h, height); ++y) for (int x = std::max(a.x, 0); x < std::min(a.x + a.w, width); ++x) put(x, y, c, cover); }
View around(const Plan& p, Area room, double scale, double x, double y) {
    View v{room, x - room.w / scale / 2, y - room.h / scale / 2, scale};
    const auto inside = [](double& at, double shown, double all) { at = all <= shown ? (all - shown) / 2 : std::clamp(at, 0.0, all - shown); };
    inside(v.left, room.w / scale, p.width); inside(v.top, room.h / scale, p.height); return v;
}
View whole(const Plan& p, const Seen& seen, Area room, double most) {
    int x0 = p.width, y0 = p.height, x1 = 0, y1 = 0;
    for (int y = 0; y < p.height; ++y) for (int x = 0; x < p.width; ++x) if (p.walkable(x, y) && seen(x, y)) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1); }
    if (x0 >= x1) { x0 = y0 = 0; x1 = p.width; y1 = p.height; }
    x0 -= 3; y0 -= 3; x1 += 3; y1 += 3;
    const double scale = std::min({most, double(room.w) / (x1 - x0), double(room.h) / (y1 - y0)});
    return {room, (x0 + x1) / 2.0 - room.w / scale / 2, (y0 + y1) / 2.0 - room.h / scale / 2, scale};
}

// The floor is smoothed between the middles of the tiles; the line runs where it is
// half floor. So slanted walls become slanted lines instead of stairs.
void draw_floor(Layer& to, const Plan& p, const Seen& seen, const View& v, const Inks& inks) {
    const Area r = v.room; const int y0 = std::max(r.y, 0), y1 = std::min(r.y + r.h, to.height), x0 = std::max(r.x, 0), x1 = std::min(r.x + r.w, to.width);
    struct Four { float f[4]; float s[4]; bool any; } four{}; int at_x = -1 << 20, at_y = at_x;
    for (int y = y0; y < y1; ++y) {
        const double ty = v.top + (y + 0.5 - r.y) / v.scale - 0.5; const int iy = int(std::floor(ty)); const float fy = float(ty - iy);
        for (int x = x0; x < x1; ++x) {
            const double tx = v.left + (x + 0.5 - r.x) / v.scale - 0.5; const int ix = int(std::floor(tx)); const float fx = float(tx - ix);
            if (ix != at_x || iy != at_y) {
                at_x = ix; at_y = iy; four.any = false;
                for (int k = 0; k < 4; ++k) { const int cx = ix + (k & 1), cy = iy + (k >> 1); const bool floor = p.walkable(cx, cy); four.f[k] = floor; four.s[k] = cx >= 0 && cy >= 0 && cx < p.width && cy < p.height && seen(cx, cy); four.any |= floor && four.s[k] > 0; }
            }
            if (!four.any) continue;
            const auto mix = [&](const float* q) { return (q[0] * (1 - fx) + q[1] * fx) * (1 - fy) + (q[2] * (1 - fx) + q[3] * fx) * fy; };
            const float f = mix(four.f), shown = std::min(1.0f, mix(four.s) * 1.6f); if (f <= 0.02f || shown <= 0) continue;
            const float gx = (four.f[1] - four.f[0]) * (1 - fy) + (four.f[3] - four.f[2]) * fy, gy = (four.f[2] - four.f[0]) * (1 - fx) + (four.f[3] - four.f[1]) * fx;
            const float steep = std::sqrt(gx * gx + gy * gy), far = steep < 0.001f ? 1000.0f : (f - 0.5f) / steep * float(v.scale);          // pixels inside the edge
            const float in = std::clamp(far + 0.5f, 0.0f, 1.0f); if (in > 0) to.put(x, y, inks.floor, int(in * shown * float(inks.floor_cover)));
            const float on = std::clamp(inks.line_width / 2 + 0.5f - std::abs(far - inks.line_width / 2 + 1), 0.0f, 1.0f); if (on > 0) to.put(x, y, inks.line, int(on * shown * float(inks.line_cover)));
        }
    }
}

namespace {
// A shape of parts in units around a middle.
struct Pen {
    Layer& to; double x, y, u;
    void box(double l, double t, double r, double b, Colour c) const { const int x0 = int(std::lround(x + l * u)), y0 = int(std::lround(y + t * u)); to.fill({x0, y0, std::max(1, int(std::lround(x + r * u)) - x0), std::max(1, int(std::lround(y + b * u)) - y0)}, c); }
    void disc(double radius, Colour c) const {
        const double r = radius * u; for (int py = int(y - r - 1); py <= int(y + r + 1); ++py) for (int px = int(x - r - 1); px <= int(x + r + 1); ++px) to.put(px, py, c, int(std::clamp(r + 0.5 - std::hypot(px + 0.5 - x, py + 0.5 - y), 0.0, 1.0) * 255));
    }
};
}
// Closed: a golden box with a lock. Open: the outline of a box, its lid up and empty.
void draw_chest(Layer& to, double x, double y, double unit, bool open) {
    const Pen p{to, x, y, unit};
    if (!open) { p.box(-5, -4, 5, 4, dark); p.box(-4, -3, 4, 3, gold); p.box(-4, -1, 4, -0.2, dark); p.box(-1, -1, 1, 1.2, white); return; }
    p.box(-4.6, -1.6, 4.6, 4.6, dark); p.box(-4, -1, -3, 4, grey); p.box(3, -1, 4, 4, grey); p.box(-4, 3, 4, 4, grey);
    for (int i = 0; i < 9; ++i) { const double a = -4 + i, b = -2 - i * 0.45; p.box(a - 0.6, b - 1.4, a + 1.6, b + 0.8, dark); }
    for (int i = 0; i < 9; ++i) { const double a = -4 + i, b = -2 - i * 0.45; p.box(a, b - 0.8, a + 1, b + 0.2, grey); }
}
void draw_way(Layer& to, double x, double y, double unit) {          // a doorway
    const Pen p{to, x, y, unit}; p.box(-3.2, -4.2, 3.2, 4.2, dark); p.box(-2.4, -3.4, 2.4, 3.4, green); p.box(-1.1, -1.6, 1.1, 3.4, dark);
}
void draw_star(Layer& to, double x, double y, double unit) {
    const auto draw = [&](double size, Colour c) {                   // four long points
        for (int py = int(y - size - 1); py <= int(y + size + 1); ++py) for (int px = int(x - size - 1); px <= int(x + size + 1); ++px) {
            const double dx = std::abs(px + 0.5 - x) / size, dy = std::abs(py + 0.5 - y) / size, inside = 1 - (std::sqrt(dx) + std::sqrt(dy));
            to.put(px, py, c, int(std::clamp(0.5 + inside * size * 0.8, 0.0, 1.0) * 255));
        }
    };
    draw(9.5 * unit, {20, 16, 0}); draw(7.5 * unit, {255, 236, 120});
}
void draw_dot(Layer& to, double x, double y, double unit) { const Pen pen{to, x, y, unit}; pen.disc(1.5, {20, 16, 0}); pen.disc(1.0, {255, 218, 0}); }
void draw_you(Layer& to, double x, double y, double unit) { const Pen p{to, x, y, unit}; p.disc(4.4, dark); p.disc(3.8, white); p.disc(2.7, red); }

namespace {
// Every dot of a square around the middle where `inside` is true, with soft edges.
template <class Inside> void shape(Layer& to, double x, double y, double unit, double reach, Colour c, const Inside& inside) {
    const double r = reach * unit + 1;
    for (int py = int(std::floor(y - r)); py <= int(y + r); ++py) for (int px = int(std::floor(x - r)); px <= int(x + r); ++px) {
        int in = 0; for (int i = 0; i < 16; ++i) in += inside((px + (i % 4 + 0.5) / 4 - x) / unit, (py + (i / 4 + 0.5) / 4 - y) / unit);
        to.put(px, py, c, in * 255 / 16);
    }
}
void draw_sign(Layer& to, double x, double y, double unit, notes::Sign sign, bool chosen);
bool in_box(double u, double v, double l, double t, double r, double b) { return u >= l && u <= r && v >= t && v <= b; }
}
// The small maps are drawn anew with every step, so a sign is worked out once for its size and then only laid on.
void draw_note(Layer& to, double x, double y, double unit, notes::Sign sign, bool chosen) {
    static std::map<std::tuple<int, int, bool>, Layer> done; const auto key = std::tuple(int(sign), int(std::lround(unit * 64)), chosen);
    const int side = int(std::ceil(unit * (chosen ? 1.3 : 1) * 10)) + 2, high = int(std::ceil(unit * (chosen ? 1.3 : 1) * 16)) + 2, low = int(std::ceil(unit * 4)) + 2;
    auto found = done.find(key);
    if (found == done.end()) { if (done.size() > 60) done.clear(); Layer l(2 * side + 1, high + low); draw_sign(l, side + 0.5, high, unit, sign, chosen); found = done.emplace(key, std::move(l)).first; }
    const auto& l = found->second; const int left = int(std::floor(x)) - side, top = int(std::lround(y)) - high;
    for (int v = 0; v < l.height; ++v) for (int u = 0; u < l.width; ++u) { const auto* p = &l.rgba[std::size_t((v * l.width + u) * 4)]; if (p[3]) to.put(left + u, top + v, {p[0], p[1], p[2]}, p[3]); }
}
namespace {
void draw_sign(Layer& to, double x, double y, double unit, notes::Sign sign, bool chosen) {
    const double size = chosen ? unit * 1.3 : unit;
    const auto plate = [](double grow) { return [grow](double u, double v) { v += 8; const double a = std::max(std::abs(u) - 3.6, 0.0), b = std::max(std::abs(v) - 3.6, 0.0); return a * a + b * b < (1.6 + grow) * (1.6 + grow) || (v > 0 && v < 8 + grow * 1.6 && std::abs(u) < (8 + grow * 1.6 - v) * 0.62); }; };
    shape(to, x, y, size, 15, dark, plate(chosen ? 2.0 : 0.9)); if (chosen) shape(to, x, y, size, 15, gold, plate(1.1)); shape(to, x, y, size, 14, {244, 247, 255}, plate(0));
    y -= 8 * size; const auto draw = [&](Colour c, const auto& inside) { shape(to, x, y, size, 5, c, inside); };
    switch (sign) {
    case notes::Sign::star: draw({150, 60, 220}, [](double u, double v) {      // five points, unlike the star of the next goal
        v -= 0.3; const double r = std::hypot(u, v), fifth = 6.283185 / 5, a = std::abs(std::remainder(std::atan2(u, -v), fifth)); constexpr double out = 4.6, in = 1.9;
        const double ex = in * std::cos(fifth / 2) - out, ey = in * std::sin(fifth / 2), px = r * std::cos(a) - out, py = r * std::sin(a); return ex * py - ey * px > 0; }); break;
    case notes::Sign::chest: draw({168, 96, 16}, [](double u, double v) { return in_box(u, v, -4, -3, 4, 3.2) && !in_box(u, v, -4, -0.6, -1.3, 0.1) && !in_box(u, v, 1.3, -0.6, 4, 0.1) && !in_box(u, v, -0.7, -0.6, 0.7, 1.1); }); break;
    case notes::Sign::door: draw({16, 128, 66}, [](double u, double v) { return in_box(u, v, -2.7, -4, 2.7, 4) && std::hypot(u - 1.3, v - 0.4) > 0.75; }); break;
    case notes::Sign::person: draw({28, 96, 220}, [](double u, double v) { return std::hypot(u, v + 2.1) < 1.9 || (v > 0.3 && v < 4 && std::hypot(u / 3.4, (v - 4) / 3.7) < 1); }); break;
    case notes::Sign::question: draw({44, 52, 120}, [](double u, double v) {
        const double r = std::hypot(u, v + 1.7); return (r < 2.5 && r > 1.1 && (v < -1.7 || u > 0)) || in_box(u, v, -0.7, -0.6, 0.7, 1.6) || std::hypot(u, v - 3.2) < 0.95; }); break;
    case notes::Sign::danger: draw({226, 38, 38}, [](double u, double v) { return v > -4.2 && v < 3.6 && std::abs(u) < (v + 4.2) * 0.58 && !in_box(u, v, -0.55, -1.8, 0.55, 1.1) && std::hypot(u, v - 2.2) > 0.65; }); break;
    case notes::Sign::shop: draw({206, 112, 0}, [](double u, double v) {      // a purse
        return (std::hypot(u / 3.7, (v - 1) / 3.1) < 1 || (v > -4.2 && v < -1.6 && std::abs(u) < 1.0 + std::abs(v + 2.7) * 0.9)) && !in_box(u, v, -1.7, -2.6, 1.7, -2.0) && std::abs(std::hypot(u, v - 1.1) - 1.2) > 0.4; }); break;
    }
}
}
void draw_cursor(Layer& to, double x, double y, double unit) {       // four corners around the spot
    for (const auto& [reach, wide, c] : {std::tuple{6.0, 1.9, dark}, {5.6, 1.1, Colour{109, 255, 255}}}) shape(to, x, y, unit, 7, c, [reach = reach, wide = wide](double u, double v) {
        u = std::abs(u); v = std::abs(v); return u < reach && v < reach && (u > reach - wide || v > reach - wide) && u > 2.2 && v > 2.2; });
}

} // namespace ed::atlas
