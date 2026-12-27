// Draws a dragon attack; when what happens is in dragon_show.hpp.
#include "dragon_show.hpp"
#include "../rules/stage_directions.hpp"
#include "pce/port_render.hpp"
#include <cmath>
#include <string>

namespace ed::dragon {
namespace {

// The battlefield within its frame, in dots of the game's picture.
constexpr int left = 88, top = 16, right = 248, bottom = 160, wide = right - left, high = bottom - top;
struct Colour { int r, g, b; };
constexpr Colour fire_colours[] = {{109, 0, 0}, {182, 36, 0}, {219, 73, 0}, {255, 146, 0}, {255, 219, 36}, {255, 255, 182}};
constexpr float pi = 3.14159265f;

// Of the console's 512 colours, so that it looks at home.
std::uint8_t level(float v) { return std::uint8_t(std::lround(std::clamp(v, 0.f, 255.f) * 7 / 255) * 255 / 7); }
Colour from_console(int c) { return {(c >> 3 & 7) * 255 / 7, (c >> 6 & 7) * 255 / 7, (c & 7) * 255 / 7}; }
// The dragon is blue; the others have the keepsake's colour. Claws, horns and the shadow stay.
Colour painted(int which, int c) {
    const int r = c >> 3 & 7, g = c >> 6 & 7, b = c & 7; if (b <= std::max(r, g)) return from_console(c);
    const auto make = [](int red, int green, int blue) { return Colour{std::clamp(red, 0, 7) * 255 / 7, std::clamp(green, 0, 7) * 255 / 7, std::clamp(blue, 0, 7) * 255 / 7}; };
    switch (which) {
    case silver: return make(b - 1, b - 1, b - 1);
    case violet: return make(b - 2, b - 3, b);
    case golden: return make(b, b - 1, r);
    case black: return make(r - 1, r - 1, r);
    default: return make(b, r - (r > 1), r);
    }
}

// Small numbers that anybody can compute, for things that should look accidental.
int scatter(int n) { unsigned v = unsigned(n) * 2654435761u; v ^= v >> 15; v *= 2246822519u; return int((v ^ v >> 13) & 0x7FFF); }

constexpr std::uint8_t digits[10][7] = {{14, 27, 27, 27, 27, 27, 14}, {6, 14, 6, 6, 6, 6, 15}, {14, 27, 3, 6, 12, 24, 31}, {30, 3, 3, 14, 3, 3, 30}, {3, 7, 15, 27, 31, 3, 3},
    {31, 24, 30, 3, 3, 27, 14}, {14, 24, 30, 27, 27, 27, 14}, {31, 3, 3, 6, 6, 12, 12}, {14, 27, 27, 14, 27, 27, 14}, {14, 27, 27, 27, 15, 3, 14}};

class Painter {
public:
    Painter(const pce::DesktopFrameInput& input, pce::VideoFrame& frame) : input(input), frame(frame), shift((int(frame.width) - int(input.guest.width)) / 2) {
        const auto* video = input.video_state(); if (!video) return;
        std::copy(video->satb.begin(), video->satb.end(), list.begin()); vram = video->vram; mode = video->vdc_registers[9]; all = figures(-1000);
    }
    int work(int at) const { return input.peek(memory::work(std::uint32_t(at))).value_or(0); }
    int of(int column, int who) const { return input.peek(memory::stats(std::uint32_t(column + who))).value_or(0); }
    // Dots of the battlefield where somebody stands whose feet are further down than `line`.
    std::vector<std::uint8_t> figures(int line) const {
        std::vector<std::uint8_t> out(std::size_t(wide * high)); if (vram.empty()) return out;
        auto some = list;
        for (std::size_t i = 0; i < 64; ++i) { constexpr int heights[] = {16, 32, 64, 64}; if ((some[i * 4] & 0x3FF) - 64 + heights[some[i * 4 + 3] >> 12 & 3] <= line) some[i * 4] = 0; }
        const auto plane = pce::sample_port_sprites({.satb = some, .vram = vram, .width = unsigned(wide), .height = unsigned(high), .x = left, .y = top, .mode = mode, .line_limit = 0});
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = plane.sprites[i] != 0;
        return out;
    }
    bool somebody(int x, int y) const { return all[std::size_t((y - top) * wide + x - left)]; }
    static bool inside(int x, int y) { return x >= left && x < right && y >= top && y < bottom; }
    std::uint8_t* at(int x, int y) { return &frame.rgb[(std::size_t(y) * frame.width + std::size_t(x + shift)) * 3]; }
    bool behind_them = false;                                          // draws only where nobody stands
    void dot(int x, int y, Colour c) { if (inside(x, y) && !(behind_them && somebody(x, y))) { auto* to = at(x, y); to[0] = std::uint8_t(c.r); to[1] = std::uint8_t(c.g); to[2] = std::uint8_t(c.b); } }
    void disc(float x, float y, float r, Colour c) { for (int dy = int(-r); dy <= int(r); ++dy) for (int dx = int(-r); dx <= int(r); ++dx) if (float(dx * dx + dy * dy) <= r * r) dot(int(x) + dx, int(y) + dy, c); }

    // The ground, not the figures: more of the colour `tint` by `red`, within `radius` of x, y; whiter by `white`; and it trembles in the heat.
    void ground(float red, int x0, int y0, float radius, float white, float heat, int clock, std::array<float, 3> tint = {1, 0, 0}, float covers = .3f) {
        if (red <= 0 && white <= 0 && heat <= 0) return;
        std::vector<std::uint8_t> old(std::size_t(wide * 3));
        for (int y = top; y < bottom; ++y) {
            std::copy_n(at(left, y), old.size(), old.begin());
            const int sway = int(std::lround(heat * std::sin(float(y) / 5.f + float(clock) / 9.f)));
            for (int x = left; x < right; ++x) if (!somebody(x, y)) {
                int from = std::clamp(x + sway, left, right - 1); if (somebody(from, y)) from = x;
                const auto* c = &old[std::size_t((from - left) * 3)]; const bool lit = float((x - x0) * (x - x0) + (y - y0) * (y - y0)) <= radius * radius;
                const float r = lit ? red : 0, keep = 1 - r * covers, more = white * 255; auto* to = at(x, y);
                for (std::size_t i = 0; i < 3; ++i) to[i] = level(float(c[i]) * (keep + (1 - keep) * tint[i]) + r * 220 * tint[i] + more);
            }
        }
    }
    void figure(int x, int y, int number, int which, bool white, bool in_front = false) {
        if (!picture.there()) return;
        const auto before = figures(in_front ? 1000 : y + size);                        // who stands further down is in front
        for (int dy = 0; dy < size; ++dy) for (int dx = 0; dx < size; ++dx) {
            const int c = picture.dots[std::size_t((number * size + dy) * size + dx)]; const int px = x + dx, py = y + dy;
            if (c && inside(px, py) && !before[std::size_t((py - top) * wide + px - left)]) dot(px, py, white ? Colour{255, 255, 255} : painted(which, picture.colours[std::size_t(c)]));
        }
    }
    // A whirling ball with five arms.
    void ball(float x, float y, float r, float turn) {
        for (int dy = int(-r); dy <= int(r); ++dy) for (int dx = int(-r); dx <= int(r); ++dx) {
            const float far = std::sqrt(float(dx * dx + dy * dy)) / r; if (far > 1) continue;
            const float arms = std::cos(5 * (std::atan2(float(dy), float(dx)) + turn + far * .9f)), rings = std::sin(far * 13 - turn * 3);
            const float heat = (1 - far) * 4.2f + arms * 1.3f + rings * .7f + .9f; dot(int(x) + dx, int(y) + dy, fire_colours[std::clamp(int(heat), 0, 5)]);
        }
    }
    // A crystal, or as much of it as is out of the ground; x, y is the middle of its foot.
    void crystal(int x, int y, int out) {
        constexpr int tall = 24, broad = 8; constexpr Colour light{219, 219, 255}, middle{146, 109, 219}, dark{73, 36, 146}, edge{36, 0, 73};
        for (int row = 0; row < std::min(out, tall); ++row) {
            const int half = row < 9 ? row * broad / 9 : row < 17 ? broad : broad - (row - 17) / 2;
            for (int dx = -half; dx <= half; ++dx) {
                const int cut = row < 9 ? row / 3 : 3, zigzag = std::abs((row + (dx > 0 ? 4 : 0)) % 10 - 5);
                dot(x + dx, y - out + row, std::abs(dx) == half ? edge : std::abs(std::abs(dx) - cut) < 1 || zigzag == std::abs(dx) / 2 ? light : dx < -cut ? middle : dx > cut ? dark : middle);
            }
        }
    }
    // Two of them close around an enemy, and break.
    void crystals(const Show::Hit& h, int age) {
        const auto b = enemy(h.who); const int x = b.x + b.w / 2, foot = b.y + b.h + 2, apart = std::max(b.w / 2 + 2, 10);
        for (int side = -1; side <= 1; side += 2) {
            if (age < 36) { crystal(x + side * apart, foot, std::min(age * 3, 24)); continue; }
            for (int i = 0; i < 4 && age < 54; ++i) { const float t = float(age - 36); disc(float(x + side * (apart / 2 + i * 2)) + float(side) * t * (.35f + float(i) * .12f), float(foot - 4 - i * 6) - t * .7f + t * t * .06f, t < 9 ? 2 : 1, i & 1 ? Colour{219, 219, 255} : Colour{146, 109, 219}); }
        }
    }
    void flame(int x, int y, int flicker) {
        for (int row = -6; row <= 3; ++row) { const int half = row < -2 ? (row + 7) / 3 : row < 2 ? 2 : 1; for (int dx = -half; dx <= half; ++dx) dot(x + dx, y + row - (flicker & 1), fire_colours[std::clamp(5 - std::abs(dx) - (row < -3 ? 2 : row > 1), 1, 5)]); }
    }
    // A row of fireballs turns once around him; the flames at its end go on around, and out.
    void whirl(int x, int y, int age) {
        const auto around = [&](int when) { return -pi / 2 + float(when) * 2 * pi / 42; };
        for (int i = 5; i >= 1 && age < 42; --i) { const float far = std::min(float(i) * 8, float(age) * 3 + 8), turn = around(age - i / 2); disc(float(x) + std::cos(turn) * far, float(y) + std::sin(turn) * far, 3, fire_colours[2 + (i + age / 3) % 3]); disc(float(x) + std::cos(turn) * far, float(y) + std::sin(turn) * far, 1, fire_colours[5]); }
        for (int i = 0; i < 6; ++i) { const int when = age - 14 - i * 4; if (when < 0 || when > 76) continue; const float turn = -pi / 2 + float(when) * 2 * pi / 60; flame(x + int(std::cos(turn) * 44), y + int(std::sin(turn) * 44), when / 4 + i); }
    }
    // His likeness flies to an enemy, x, y being where from, and snaps at it from either side.
    void bite(const Show::Hit& h, int x, int y, int age) {
        const auto b = enemy(h.who); const int to_x = b.x + b.w / 2 - size / 2, to_y = b.y + b.h - size + 2; constexpr int flight = 18;
        if (age < flight + 6) for (int i = 5; i >= 0; --i) { const float t = std::clamp(float(age - i) / flight, 0.f, 1.f); if (age > i) figure(x + int(float(to_x - x) * t), y + int(float(to_y - y) * t), away_facing, golden, false, true); }
        else if (age < 78) {
            const bool from_left = age < 50; const int lunge = (age - 24) % 27 < 10 ? 3 : 0;
            figure(to_x + (from_left ? -10 + lunge : 10 - lunge), to_y, (from_left ? 0 : 8) + (age / 8 & 1), golden, false, true);
            if (lunge) for (int i = 0; i < 5; ++i) { const int a = scatter(age / 2 * 7 + i); disc(float(b.x + b.w / 2 + a % 9 - 4), float(b.y + b.h / 2 + a / 16 % 9 - 4), 1, i & 1 ? Colour{146, 255, 182} : Colour{36, 182, 109}); }
        } else figure(to_x, to_y, away_facing, golden, false, true);
    }
    // The other side: arms of dark violet wind into a black middle, x0, y0.
    static Colour beyond(float dx, float dy, int clock) {
        constexpr Colour shades[] = {{0, 0, 0}, {36, 0, 36}, {36, 0, 73}, {73, 0, 109}, {109, 36, 182}, {182, 109, 255}};
        const float far = std::sqrt(dx * dx + dy * dy); if (far < 7) return shades[0]; if (far < 9) return shades[5];
        const float arms = std::sin(2 * std::atan2(dy, dx) + std::log(far) * 6 + float(clock) * .13f), fine = std::sin(5 * std::atan2(dy, dx) - std::log(far) * 9 + float(clock) * .07f);
        return shades[std::clamp(int(1.4f + arms * 1.5f + fine * .7f + 12 / far), 0, 4)];
    }
    struct Rift { int x, y, clock; float radius; };
    // Three claw marks, one after the other.
    void claws(const Rift& r, int age) {
        behind_them = age >= Show::tears;
        for (int k = 0; k < 3; ++k) {
            const float drawn = std::clamp(float(age - 9 * (k + 1)) / 8, 0.f, 1.f); if (drawn <= 0) continue;
            for (int pass = 0; pass < 2; ++pass) for (float f = 0; f <= drawn; f += .008f) {
                const float across = 4 * f * (1 - f), wide = across * (1.5f + float(std::max(age - 34, 0)) * .15f) + (pass ? 0 : 1.5f);
                const float x = float(r.x) + float(k - 1) * 22 + 34 - f * 68 + across * 6, y = float(r.y) - 48 + f * 96; disc(x, y, wide, pass ? Colour{0, 0, 0} : Colour{182, 109, 255});
            }
        }
        behind_them = false;
    }
    // The rift spreads, and pulls in one enemy after the other. `ages` says since when; `stays` who doesn't go.
    void rift(const Rift& r, const std::vector<Show::Hit>& hits, const std::vector<int>& ages) {
        std::vector<Box> boxes; for (const auto& h : hits) boxes.push_back(enemy(h.who));
        std::vector<signed char> whose(std::size_t(wide * high), -1); const std::vector<std::uint8_t> old(frame.rgb);
        const auto apart = [](int v, int from, int size) { return std::max({from - v, v - (from + size - 1), 0}); };
        for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) {
            const std::size_t i = std::size_t((y - top) * wide + x - left); int near = 24;
            if (all[i]) for (std::size_t k = 0; k < boxes.size(); ++k) if (const int d = apart(x, boxes[k].x, boxes[k].w) + apart(y, boxes[k].y, boxes[k].h); d < near) { near = d; whose[i] = static_cast<signed char>(k); }
            const float dx = float(x - r.x), dy = float(y - r.y), far = std::sqrt(dx * dx + dy * dy); if (far > r.radius) continue;
            if (all[i] && (whose[i] < 0 || ages[std::size_t(whose[i])] < 0)) continue;                     // still stands there
            dot(x, y, far > r.radius - 2 ? Colour{219, 182, 255} : beyond(dx, dy, r.clock));
        }
        for (int i = 0; i < 28; ++i) {                                // sparks fall in
            const float t = float((r.clock * 2 + scatter(i) % 90) % 90) / 90, far = (1 - t * t) * 110, turn = float(scatter(i + 40)) + t * 4; if (far > r.radius) continue;
            const int x = r.x + int(std::cos(turn) * far), y = r.y + int(std::sin(turn) * far); if (inside(x, y) && whose[std::size_t((y - top) * wide + x - left)] < 0) dot(x, y, {219, 182, 255});
        }
        for (std::size_t k = 0; k < hits.size(); ++k) {
            const int age = ages[k]; if (age < 0) continue;
            const bool goes = hits[k].damage != 0; const float u = goes ? std::clamp(float(age) / Show::swallows, 0.f, 1.f) : 0; if (u >= 1) continue;
            const auto& b = boxes[k]; const float cx = float(b.x) + float(b.w) / 2, cy = float(b.y) + float(b.h) / 2, way = std::atan2(float(r.y) - cy, float(r.x) - cx), pull = u * u;
            const float x0 = cx + (float(r.x) - cx) * pull, y0 = cy + (float(r.y) - cy) * pull, along = (1 - pull) * (1 + 1.6f * u), across = (1 - pull) * (1 - .25f * u) + .05f, spin = u * u * u * 5;
            const float shake = goes ? 4 * u * (1 - u) * 4 : age < 40 ? 2.5f : 0;
            for (int y = std::max(int(y0) - 48, top); y < std::min(int(y0) + 48, bottom); ++y) for (int x = std::max(int(x0) - 48, left); x < std::min(int(x0) + 48, right); ++x) {
                const float dx = float(x) - x0, dy = float(y) - y0, a = (dx * std::cos(way) + dy * std::sin(way)) / along, p = (dy * std::cos(way) - dx * std::sin(way)) / across;
                const int fx = int(std::lround(cx + a * std::cos(way + spin) - p * std::sin(way + spin) + shake * std::sin(float(y) * .5f + float(age) * .5f))), fy = int(std::lround(cy + a * std::sin(way + spin) + p * std::cos(way + spin)));
                if (!inside(fx, fy) || whose[std::size_t((fy - top) * wide + fx - left)] != static_cast<signed char>(k)) continue;
                const auto* c = &old[(std::size_t(fy) * frame.width + std::size_t(fx + shift)) * 3]; const float dim = 1 - .6f * u;
                dot(x, y, {level(float(c[0]) * dim + 50 * u), level(float(c[1]) * dim), level(float(c[2]) * dim + 90 * u)});
            }
        }
    }
    // Glitter that blows over the field from the top right.
    void glitter(int age) {
        for (int i = 0; i < 26; ++i) {
            const int begins = i * 5 + scatter(i) % 9, since = age - begins; if (since < 0 || since > 90) continue;
            const float x = float(right + 6 - scatter(i + 50) % 70) - float(since) * 2.2f, y = float(top - 8 + scatter(i + 90) % 60) + float(since) * 1.7f; const int arm = i % 3 ? since / 6 % 2 : 1 + since / 5 % 2;
            for (int d = -arm; d <= arm; ++d) { const Colour c = d ? Colour{182, 146, 255} : Colour{255, 255, 255}; dot(int(x) + d, int(y), c); dot(int(x), int(y) + d, c); }
        }
    }
    void star(int x, int y, int age) {
        if (age < 0 || age >= 14) return; const float inner = float(age) * .5f, outer = 3 + float(age) * .7f;
        for (int ray = 0; ray < 8; ++ray) for (float d = inner; d <= outer; d += .7f) dot(x + int(std::lround(std::cos(float(ray) * pi / 4) * d)), y + int(std::lround(std::sin(float(ray) * pi / 4) * d)), age & 2 ? Colour{255, 255, 146} : Colour{255, 146, 0});
        if (age < 6) disc(float(x), float(y), 2, {255, 255, 219});
    }
    // One digit after the other jumps up and comes to rest.
    void number(int x, int y, int value, int age) {
        const auto text = std::to_string(value); const int broad = int(text.size()) * 7, start = std::clamp(x - broad / 2, left + 1, right - broad - 1); y = std::max(y, top + 11);
        for (int pass = 0; pass < 2; ++pass) for (std::size_t i = 0; i < text.size(); ++i) {
            const int since = age - int(i) * 4; if (since < 0) continue; const int up = since < 12 ? since * (12 - since) / 4 : 0;
            for (int dy = 0; dy < 7; ++dy) for (int dx = 0; dx < 5; ++dx) if (digits[text[i] - '0'][dy] >> (4 - dx) & 1) {
                const int px = start + int(i) * 7 + dx, py = y + dy - up;
                if (pass) dot(px, py, {255, 255, 255}); else for (int a = -1; a <= 1; ++a) for (int b = -1; b <= 1; ++b) dot(px + a, py + b, {0, 0, 0});
            }
        }
    }
    struct Box { int x, y, w, h; };
    Box enemy(int who) const {
        const int f = work(0x298C + of(0xEB4A, who) % 38) % 32; const auto word = [&](int low, int high) { return int(std::int16_t(work(low + f) | work(high + f) << 8)); };
        return {word(0x2D01, 0x2D21), word(0x2D41, 0x2D61), std::max(of(0xE983, who), 1) * 8, std::max(of(0xE990, who), 1) * 8};
    }
    void silhouette(const Box& b) { for (int y = b.y - 8; y < b.y + b.h; ++y) for (int x = b.x - 4; x < b.x + b.w + 4; ++x) if (inside(x, y) && somebody(x, y)) dot(x, y, {255, 255, 255}); }
    void hit(const Show::Hit& h, int age, bool strong) {
        if (age < 0) return; const auto b = enemy(h.who); const int x = b.x + b.w / 2, y = b.y + b.h / 2;
        if (strong && age < 8) silhouette(b);
        star(x, y, age); if (age >= 8) number(x, y - 3, h.damage, age - 8);
    }
private:
    const pce::DesktopFrameInput& input; pce::VideoFrame& frame; int shift; std::array<std::uint16_t, 256> list{}; std::span<const std::uint16_t> vram; std::uint16_t mode = 0;
    std::vector<std::uint8_t> all = std::vector<std::uint8_t>(std::size_t(wide * high));
};
float along(int now, int from, int to) { return std::clamp(float(now - from) / float(to - from), 0.f, 1.f); }

} // namespace

void draw(const pce::DesktopFrameInput& input, pce::VideoFrame& frame) {
    const Show& s = show; if (!s.on() || input.guest.width < 256 || input.guest.height < 200 || frame.height != input.guest.height) return;
    Painter p(input, frame); if (!(p.work(0x2083) & 1)) return;
    const int t = s.clock; const auto home = s.home[std::size_t(s.actor() % party_slots)]; const int x = home.x + 8, y = home.y + 6;       // his middle
    const auto dragon = [&](int facing, bool white) { p.figure(x - size / 2, home.y + 18 - size, facing + (t / 16 & 1), s.which(), white); };
    if (s.leaving) {
        if (t < Show::back_to_him) dragon(away_facing, t >= 14 && (t < 24 || t & 2));
        return;
    }
    const int storm = s.storm(), end = s.last();
    if (t < Show::first_blow) {                                       // the change
        const float radius = t < Show::burst ? 24 * along(t, Show::glow, Show::glow + 40) : 24 + 200 * along(t, Show::burst, Show::all_red);
        const float red = t < Show::burst ? .4f : t < Show::all_red ? .4f + .6f * along(t, Show::burst, Show::burst + 40) : 1 - along(t, Show::all_red + 20, Show::clear_again);
        if (t >= Show::glow) p.ground(red, x, y, radius, 0, 0, t, s.which() == silver ? std::array{1.f, 1.f, 1.f} : s.which() == golden ? std::array{1.f, 1.f, 0.f} : s.which() == black ? std::array{.2f, 0.f, .4f} : s.which() == violet ? std::array{1.f, 0.f, 1.f} : std::array{1.f, 0.f, 0.f}, s.which() == black ? 1.f : .3f);
        if (t >= Show::lights && t < Show::burst) for (int k = 0; k < 2; ++k) {      // two lights, wide at first
            const float turn = float(t) * .13f + float(k) * pi, far = 22 - 12 * along(t, Show::lights, Show::burst);
            p.disc(float(x) + std::cos(turn) * far, float(y) + std::sin(turn) * far * .8f, 3 + 1.8f * std::sin(turn), {109, 182, 255});
        }
        if (t >= Show::changed) dragon(facing_us, t < Show::changed + 14 && !(t & 4));
        return;
    }
    const auto blows = [&] { for (std::size_t i = 0; i < s.strikes.size(); ++i) if (const int age = t - Show::first_blow - int(i) * Show::blow; age < Show::blow - 4) p.hit(s.strikes[i], age, false); };
    const auto breath = [&] { for (std::size_t i = 0; i < s.breaths.size(); ++i) if (const int age = t - s.first_breath() - int(i) * s.breath() - s.lands(); age < s.breath() - s.lands() - 4) p.hit(s.breaths[i], age, true); };
    if (s.which() == violet) {
        dragon(t < s.fire() ? facing_us : away_facing, false); blows();
        if (t >= s.fire()) p.glitter(t - s.fire());
        for (std::size_t i = 0; i < s.breaths.size(); ++i) if (const int age = t - s.first_breath() - int(i) * s.breath(); age >= 0 && age < 54) p.crystals(s.breaths[i], age);
        breath(); return;
    }
    if (s.which() == black) {
        const int age = t - s.fire(), closing = end - Show::closes; const float radius = t < closing ? 175 * along(age, Show::tears, Show::opens) : 175 * (1 - along(t, closing, end - 8));
        const Painter::Rift rift{(left + right) / 2, top + 52, t, radius};
        if (age >= 0 && age < Show::opens) p.claws(rift, age);
        if (age >= Show::tears && radius > 0) { std::vector<int> ages; for (std::size_t i = 0; i < s.breaths.size(); ++i) ages.push_back(t - s.first_breath() - int(i) * s.breath()); p.rift(rift, s.breaths, ages); }
        dragon(age < 0 ? facing_us : away_facing, false); blows(); return;
    }
    if (s.which() == golden) {
        dragon(t < s.fire() ? facing_us : away_facing, false); blows();
        for (std::size_t i = 0; i < s.breaths.size(); ++i) if (const int age = t - s.first_breath() - int(i) * s.breath(); age >= 0 && age < 86) p.bite(s.breaths[i], x - size / 2, home.y + 18 - size, age);
        breath(); return;
    }
    if (s.which() == silver) {
        dragon(t < s.fire() + 24 ? facing_us : away_facing, false); blows();
        if (t >= s.fire() && t < s.first_breath()) p.whirl(x, y, t - s.fire());
        breath(); return;
    }
    const float red = t < storm ? 0 : t < end - 20 ? .42f : .42f * (1 - along(t, end - 20, end));
    const float white = t < storm ? 0 : t < storm + Show::flash ? along(t, storm, storm + Show::flash) : 1 - along(t, storm + Show::flash, storm + 2 * Show::flash);
    if (t >= storm) p.ground(t < storm + Show::flash ? 0 : red, x, y, 1000, white, t < storm + Show::flash ? 0 : red / .42f * 2, t);
    dragon(t < s.fire() ? facing_us : away_facing, false);
    if (t >= s.fire() && t < storm) for (int k = 0; k < 8; ++k) {     // fire comes from eight sides
        const float turn = float(k) * pi / 4, head = 118 - 108 * along(t, s.fire(), storm);
        for (int i = 14; i >= 0; --i) { const int a = scatter(k * 97 + i * 13 + t / 2), shake = i / 3 + 1; const float far = head + float(i) * 4;
            p.disc(float(x) + std::cos(turn) * far + float(a % (2 * shake + 1) - shake), float(y) + std::sin(turn) * far + float(a / 64 % (2 * shake + 1) - shake), std::max(4.5f - float(i) * .3f, .5f), fire_colours[std::clamp(5 - i / 3 - (a >> 5 & 1), 0, 5)]); }
    }
    if (const int age = t - s.balls_go(); age >= 0 && age < Show::balls) {      // and leaves in a widening whirl
        const float spin = float(age) * .22f, far = float(age) * float(age) * .012f + float(age) * .45f;
        for (int k = 0; k < 4; ++k) { const float turn = float(k) * pi / 2 + float(age) * .085f; p.ball(float(x) + std::cos(turn) * far, float(y) + std::sin(turn) * far, std::min(6.f + float(age) * .6f, 14.f), spin); }
        if (age < Show::balls - 12) p.ball(float(x), float(y) - 4, std::min(6.f + float(age) * .6f, 14.f), -spin);
    }
    blows(); breath();
}

// The figure of the opening: how to find it is the same as in Loading and find_data (direction_routines.hpp).
void read_picture(const std::vector<std::uint8_t>& area) {
    constexpr int tiles = 0x7B, colours = 0x35, parts = 0x36; picture = {};
    const auto byte = [&](std::size_t at) { return at < area.size() ? int(area[at]) : 0; };
    const auto find = [&](int number) { std::size_t at = std::size_t((byte(15) + (byte(17) >> 5)) * 0x2000 + ((byte(17) & 0x1F) << 8 | byte(16))); while (number-- > 0) at += std::size_t(byte(at) | byte(at + 1) << 8); return at + 2; };
    const auto from = [&](std::size_t at) { return [&byte, at]() mutable { return std::uint8_t(byte(at++)); }; };
    const auto layout = find(parts); if ((byte(layout) & 0x7F) != pictures || byte(find(colours)) != 1) return;
    std::vector<int> words; { const auto at = find(tiles); const int count = (byte(at + 1) & 0x7F) * 256 + byte(at); const bool two = byte(at + 1) & 0x80;
        PictureReader reader(from(at + 2)); for (int i = 0; i < count; ++i) { const int low = reader.next(0); words.push_back(low | reader.next(two) << 8); } }
    for (std::size_t half = 0; half < 2; ++half) { const auto eight = read_colours(from(find(colours) + 1 + half * 9)); std::copy(eight.begin(), eight.end(), picture.colours.begin() + std::ptrdiff_t(half * 8)); }
    std::vector<std::uint8_t> dots(std::size_t(pictures * size * size));
    for (int f = 0; f < pictures; ++f) {
        const auto entry = layout + 1 + std::size_t(f) * 2, part = entry + std::size_t(byte(entry) | byte(entry + 1) << 8);
        if (byte(part) != 1 || (byte(part + 5) & 0x31) != 0x11) return;                 // one piece of 32 x 32 each
        const int first = byte(part + 3) & ~3, flags = byte(part + 5);
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const int tx = flags & 8 ? size - 1 - x : x, at = (first + y / 16 * 2 + tx / 16) * 64; int c = 0;
            for (int k = 0; k < 4; ++k) if (const auto w = std::size_t(at + k * 16 + y % 16); w < words.size()) c |= (words[w] >> (15 - tx % 16) & 1) << k;
            dots[std::size_t((f * size + y) * size + x)] = std::uint8_t(c);
        }
    }
    picture.dots = std::move(dots);
}

} // namespace ed::dragon
