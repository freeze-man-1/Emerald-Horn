// The picture in 2, 3 or 4 times as many dots, put together from its layers: see
// FinePicture in renderer.hpp, and rules/pixel_styles.hpp for the styles.
//
// The layers come from what the graphics chip had in memory when it drew the picture.
// The result is compared with the picture that was really shown, dot by dot in the
// original size. A dot that differs (something was written while the picture was being
// drawn, too many figures in a line, letters taken out, bars added) is taken from the
// real picture. So the fine picture never shows anything that the original one doesn't.
#include "renderer.hpp"
#include "wide_map.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace ed {
using namespace wide;

struct Layers {
    // One figure: neighbours in the chip's list that touch each other.
    struct Figure { int x = 0, y = 0, width = 0, height = 0; bool front = true; Step step; std::vector<std::uint16_t> dots; DotImage image; };
    static constexpr std::int16_t unknown = -1;                      // not a tile: past the map's edge, or the frame around the picture
    int width = 0, height = 0, left = 0, normal = 0, margin = 0;     // the ground reaches `margin` dots further on every side
    int first_x = 0, first_y = 0; bool sides = false;                // where tiles begin; are the wide sides part of the map?
    std::vector<std::int16_t> ground; std::vector<Figure> figures; std::size_t count = 0;      // first on top
    DotImage ground_image, over, cover; std::vector<std::uint16_t> seen; std::vector<std::uint8_t> on_top;

    std::int16_t* row(int y) { return ground.data() + std::ptrdiff_t(y + margin) * (width + 2 * margin) + margin; }

    void read(const pce::DesktopFrameInput& input, int wide, const std::optional<Scene>& scene, int more, const std::array<std::uint16_t, 256>* beside,
              const std::array<Step, sprites_in_list>* own_steps, const std::array<Step, sprites_in_list>* beside_steps) {
        const auto& video = *input.video_state(); normal = int(input.guest.width); height = int(input.guest.height); width = wide; left = (width - normal) / 2; margin = more; sides = scene.has_value();
        ground.assign(std::size_t(width + 2 * margin) * std::size_t(height + 2 * margin), unknown);
        const int across = 256 << std::min(video.vdc_registers[9] >> 4 & 3, 2), down = video.vdc_registers[9] & 0x40 ? 512 : 256;
        // The first dot of eight in a row of a tile comes first.
        const auto eight = [&](int name, int line, std::int16_t* to) {
            const auto pattern = std::size_t((name & 0x7FF) * 16 + line); const unsigned a = video.vram[pattern], b = video.vram[pattern + 8]; const int set = name >> 8 & 0xF0;
            if (!(a | b)) { std::fill_n(to, 8, std::int16_t(0)); return; }
            for (int i = 0; i < 8; ++i) { const int bit = 7 - i; const int dot = int((a >> bit & 1) | (a >> (bit + 8) & 1) << 1 | (b >> bit & 1) << 2 | (b >> (bit + 8) & 1) << 3); to[i] = std::int16_t(dot ? set + dot : 0); }
        };
        std::int16_t eight_dots[8];
        for (int y = 0; y < height; ++y) if (video.line_displayed[std::size_t(y)]) {
            const int by = video.line_scroll_y[std::size_t(y)] & (down - 1), scroll = video.line_scroll_x[std::size_t(y)]; auto* to = row(y) + left;
            for (int x = -(scroll & 7); x < normal; x += 8) {
                eight(video.vram[std::size_t((by >> 3) * (across >> 3) + ((scroll + x) >> 3 & ((across >> 3) - 1))) & 0x7FFF], by & 7, eight_dots);
                const int from = std::max(0, -x), until = std::min(8, normal - x); std::copy(eight_dots + from, eight_dots + until, to + x + from);
            }
        }
        const int middle = height / 2; first_x = -int(video.line_scroll_x[std::size_t(middle)] & 7) + left + margin; first_y = middle - int(video.line_scroll_y[std::size_t(middle)] & 7) + margin;
        if (scene && (width > normal || margin)) {
            WideMap& map = current_map(input); const int base = input.peek(memory::work(0x2054)).value_or(0), base_high = input.peek(memory::work(0x2055)).value_or(0);
            const auto part = [&](int y, int x0, int x1) {           // of the game's own picture
                const int wy = scene->world_y + y; if (wy < 0 || wy >= map.source.height * 128) return;
                for (int x = x0; x < x1;) {
                    const int wx = scene->world_x + x, until = std::min(x1, x + 8 - (wx & 7));
                    if (wx >= 0 && wx < map.source.width * 128) {
                        const auto& tile = map.at(wx >> 3, wy >> 3); const int low = tile.number + base; eight((low & 0xFF) | ((tile.look & 0xF1) + base_high + (low >> 8)) << 8, wy & 7, eight_dots);
                        std::copy_n(eight_dots + (wx & 7), until - x, row(y) + left + x);
                    }
                    x = until;
                }
            };
            for (int y = -margin; y < height + margin; ++y) {
                if (y < 0 || y >= height) { part(y, -left - margin, normal + left + margin); continue; }
                part(y, -left - margin, 0); part(y, normal, normal + left + margin);
            }
            map.source.byte = {};
        }
        count = 0; figures_of(video, video.satb, own_steps, false); if (beside && width > normal) figures_of(video, *beside, beside_steps, true);
    }

    void figures_of(const pce::FrameVideoState& video, const std::array<std::uint16_t, 256>& list, const std::array<Step, sprites_in_list>* steps, bool only_beside) {
        constexpr int heights[] = {16, 32, 64, 64}, masks[] = {1023, 1021, 1017, 1017}; const bool two_bit = (video.vdc_registers[9] >> 2 & 3) == 1; const std::size_t begin = count; int last = -9;
        for (int i = 0; i < sprites_in_list; ++i) {
            const auto* s = &list[std::size_t(i) * 4]; const int look = s[3], tall = heights[look >> 12 & 3], broad = look & 0x100 ? 32 : 16, top = (s[0] & 1023) - 64; const Step step = steps ? (*steps)[std::size_t(i)] : Step{};
            if (!s[0] || top + tall + longest_step <= 0 || top - longest_step >= height) continue;
            int pattern = s[2] >> 1 & masks[look >> 12 & 3]; if (broad == 32) pattern &= 1022;
            for (const int turn : {0, 1024}) {
                const int first = (s[1] & 1023) - 32 - turn + left; if (first + broad + longest_step <= 0 || first - longest_step >= width) continue;
                const bool front = look & 0x80; Figure* f = nullptr;
                if (count > begin && last == i - 1) {                // does it go on where the one before ends?
                    auto& b = figures[count - 1]; const int x0 = std::min(b.x, first), y0 = std::min(b.y, top), x1 = std::max(b.x + b.width, first + broad), y1 = std::max(b.y + b.height, top + tall);
                    if (b.front == front && b.step == step && first <= b.x + b.width && b.x <= first + broad && top <= b.y + b.height && b.y <= top + tall && (x1 - x0) * (y1 - y0) <= 2 * (b.width * b.height + broad * tall)) {
                        if (x0 != b.x || y0 != b.y || x1 != b.x + b.width || y1 != b.y + b.height) {
                            std::vector<std::uint16_t> grown(std::size_t((x1 - x0) * (y1 - y0)), 0);
                            for (int y = 0; y < b.height; ++y) std::copy_n(b.dots.data() + y * b.width, b.width, grown.data() + (y + b.y - y0) * (x1 - x0) + b.x - x0);
                            b.x = x0; b.y = y0; b.width = x1 - x0; b.height = y1 - y0; b.dots.swap(grown);
                        }
                        f = &b;
                    }
                }
                if (!f) {
                    if (count == figures.size()) figures.emplace_back();
                    f = &figures[count++]; f->x = first; f->y = top; f->width = broad; f->height = tall; f->front = front; f->step = step; f->dots.assign(std::size_t(broad * tall), 0);
                }
                last = i;
                for (int row = 0; row < tall; ++row) {
                    const int line = look & 0x8000 ? tall - 1 - row : row;
                    for (int half = 0; half < broad / 16; ++half) {
                        const int cell = look & 0x800 && broad == 32 ? 1 - half : half, word = (pattern + cell) * 64 + line / 16 * 128 + (line & 15) + (two_bit ? (s[2] & 1) * 32 : 0);
                        unsigned planes[4] = {}; for (int p = 0; p < (two_bit ? 2 : 4); ++p) if (const int from = (word + p * 16) & 0xFFFF; from < 0x8000) planes[p] = video.vram[std::size_t(from)];
                        if (!(planes[0] | planes[1] | planes[2] | planes[3])) continue;
                        auto* to = f->dots.data() + (top + row - f->y) * f->width + first + half * 16 - f->x;
                        for (int dot = 0; dot < 16; ++dot) {
                            const int bit = look & 0x800 ? dot : 15 - dot, c = int((planes[0] >> bit & 1) | (planes[1] >> bit & 1) << 1 | (planes[2] >> bit & 1) << 2 | (planes[3] >> bit & 1) << 3);
                            if (const int x = first + half * 16 + dot; c && !to[dot] && !(only_beside && x >= left && x < left + normal)) to[dot] = std::uint16_t(256 + (look & 15) * 16 + c);      // the first one is on top
                        }
                    }
                }
            }
        }
    }

    // Who is seen at each dot of the picture: the number of a colour, with bit 15 if in front of the ground.
    void look_for_figures() {
        seen.assign(std::size_t(width) * std::size_t(height), 0);
        for (std::size_t i = count; i-- > 0;) {
            const auto& f = figures[i]; const int x0 = std::max(0, -f.x), x1 = std::min(f.width, width - f.x); const auto bit = std::uint16_t(f.front ? 0x8000 : 0);
            for (int y = std::max(0, -f.y); y < std::min(f.height, height - f.y); ++y) {
                const auto* from = f.dots.data() + y * f.width; auto* to = seen.data() + std::ptrdiff_t(f.y + y) * width + f.x;
                for (int x = x0; x < x1; ++x) if (from[x]) to[x] = std::uint16_t(from[x] | bit);
            }
        }
    }
    void take_away(int x, int y) { for (std::size_t i = 0; i < count; ++i) { auto& f = figures[i]; if (x >= f.x && y >= f.y && x < f.x + f.width && y < f.y + f.height) f.dots[std::size_t((y - f.y) * f.width + x - f.x)] = 0; } }

    void colour_figures(const std::array<Dot, 512>& palette) {
        for (std::size_t i = 0; i < count; ++i) {
            auto& f = figures[i]; f.image.resize(f.width, f.height);
            for (int y = 0; y < f.height; ++y) { const auto* from = f.dots.data() + y * f.width; auto* to = f.image.row(y); for (int x = 0; x < f.width; ++x) to[x] = from[x] ? palette[from[x]] : 0; }
        }
    }

    // The ground, then everybody, the last in the list first. (gx, gy): how far the ground is behind its place, in small dots.
    template <class Back> void draw(LayerPainter& painter, const Canvas& canvas, int gx, int gy, const Back& back) {
        const int n = painter.scale(); painter.draw(ground_image, first_x, first_y, -margin * n - gx, -margin * n - gy, canvas);
        for (std::size_t i = count; i-- > 0;) {
            const auto& f = figures[i]; const int to_x = f.x * n - back(f.step.x), to_y = f.y * n - back(f.step.y);
            // Somebody behind the ground hides those further back in the list even where the ground hides himself: that is how the chip works.
            const bool hides = !f.front && std::any_of(figures.begin() + std::ptrdiff_t(i) + 1, figures.begin() + std::ptrdiff_t(count), [&](const Figure& o) { return o.front && o.x < f.x + f.width && f.x < o.x + o.width && o.y < f.y + f.height && f.y < o.y + o.height; });
            if (hides) {
                cover = f.image;
                for (int y = std::max(0, -f.y); y < std::min(f.height, height - f.y); ++y) for (int x = std::max(0, -f.x); x < std::min(f.width, width - f.x); ++x)
                    if (cover.row(y)[x] && row(f.y + y)[f.x + x]) cover.row(y)[x] = ground_image.row(f.y + y + margin)[f.x + x + margin];
                painter.draw(cover, 0, 0, to_x, to_y, canvas); continue;
            }
            painter.draw(f.image, 0, 0, to_x, to_y, canvas); if (f.front) continue;
            // Behind the ground: what isn't empty there is laid over again.
            const int x0 = std::max(f.x - margin, -margin), y0 = std::max(f.y - margin, -margin), x1 = std::min(f.x + f.width + margin, width + margin), y1 = std::min(f.y + f.height + margin, height + margin); if (x0 >= x1 || y0 >= y1) continue;
            cover.resize(x1 - x0, y1 - y0); bool any = false; constexpr int b = DotImage::border;
            for (int y = std::max(y0 - b, -margin); y < std::min(y1 + b, height + margin); ++y) {
                const auto* what = row(y); const auto* from = ground_image.row(y + margin) + margin; auto* to = cover.row(y - y0) - x0;
                for (int x = std::max(x0 - b, -margin); x < std::min(x1 + b, width + margin); ++x) if (what[x]) { to[x] = from[x]; any = true; }
            }
            if (any) painter.draw(cover, first_x - margin - x0, first_y - margin - y0, x0 * n - gx, y0 * n - gy, canvas);
        }
    }
};

namespace {

void squares(const pce::VideoFrame& from, int x0, int x1, int y0, int y1, int n, pce::VideoFrame& to) {
    for (int y = y0; y < y1; ++y) {
        auto* first = &to.rgb[(std::size_t(y * n) * to.width + std::size_t(x0 * n)) * 3]; auto* t = first; const auto* f = &from.rgb[(std::size_t(y) * from.width + std::size_t(x0)) * 3];
        for (int x = x0; x < x1; ++x, f += 3) for (int i = 0; i < n; ++i, t += 3) { t[0] = f[0]; t[1] = f[1]; t[2] = f[2]; }
        for (int i = 1; i < n; ++i) std::memcpy(first + std::size_t(i) * to.width * 3, first, std::size_t((x1 - x0) * n) * 3);
    }
}
Dot dot_at(const std::uint8_t* rgb) { return dot_of(rgb[0], rgb[1], rgb[2]); }

} // namespace

void FinePicture::begin(const pce::VideoFrame& finished, int n) {
    shown_.width = finished.width * unsigned(n); shown_.height = finished.height * unsigned(n); shown_.pixel_scale = unsigned(n); shown_.display_aspect = finished.display_aspect; shown_.text = finished.text;
    shown_.rgb.resize(std::size_t(shown_.width) * shown_.height * 3); if (!layers_) layers_ = std::make_shared<Layers>();
}
// Light beside the picture has no edges to smooth and changes all the time.
void FinePicture::sides(const pce::VideoFrame& finished, int middle) {
    const int width = int(finished.width), left = (width - middle) / 2, n = painter_.scale(); if (left < 1) return;
    squares(finished, 0, left, 0, int(finished.height), n, shown_); squares(finished, left + middle, width, 0, int(finished.height), n, shown_);
}

const pce::VideoFrame& FinePicture::of(const pce::VideoFrame& finished, unsigned resolution, unsigned style, unsigned middle) {
    if (resolution < unsigned(least_scale) || !finished.width || !finished.height || finished.pixel_scale != 1 || finished.rgb.size() < std::size_t(finished.width) * finished.height * 3) return finished;
    const auto began = std::chrono::steady_clock::now(); painter_.choose(PixelStyle(style), int(std::min(resolution, unsigned(most_scale)))); const int n = painter_.scale(); begin(finished, n);
    const int width = int(finished.width), height = int(finished.height), own = middle && int(middle) < width ? int(middle) : width, left = (width - own) / 2; auto& image = layers_->ground_image; image.resize(own, height);
    for (int y = 0; y < height; ++y) { const auto* from = &finished.rgb[std::size_t(y * width + left) * 3]; auto* to = image.row(y); for (int x = 0; x < own; ++x) to[x] = dot_at(from + x * 3); }
    image.extend(); painter_.draw(image, 0, 0, left * n, 0, {shown_.rgb.data(), int(shown_.width), int(shown_.height)}); sides(finished, own);
    ++counts.whole; counts.ns += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began).count(); return shown_;
}

const pce::VideoFrame& FinePicture::of(const pce::DesktopFrameInput& input, const pce::VideoFrame& game, const pce::VideoFrame& added, const pce::VideoFrame& finished, FinalColours& colours, unsigned resolution, unsigned style) {
    if (resolution < unsigned(least_scale) || finished.pixel_scale != 1) return finished;
    const auto began = std::chrono::steady_clock::now(); const auto* video = input.video_state(); const auto& guest = input.guest; const int width = int(finished.width), height = int(finished.height), normal = int(guest.width);
    const bool usable = video && normal >= 200 && height >= 200 && guest.height == finished.height && width >= normal && (width - normal) % 2 == 0;
    for (const auto* f : {&game, &added}) if (!usable || f->width != finished.width || f->height != finished.height) return of(finished, resolution, style, unsigned(std::min(normal, width)));
    painter_.choose(PixelStyle(style), int(std::min(resolution, unsigned(most_scale)))); const int n = painter_.scale(); begin(finished, n); auto& l = *layers_;

    std::optional<Scene> scene; std::array<std::uint16_t, 256> beside{};
    if (width > normal) { WideMap& map = current_map(input); scene = on_the_map(input, *video, map); map.source.byte = {}; if (scene) beside = figures_beside(input); }
    l.read(input, width, scene, 0, scene ? &beside : nullptr, nullptr, nullptr); l.look_for_figures();

    std::array<Dot, 512> plain, palette; std::array<std::uint8_t, 512 * 3> changed;
    for (std::size_t i = 0; i < 512; ++i) { const auto c = colour(video->palette[i]); plain[i] = dot_of(c.r, c.g, c.b); changed[i * 3] = c.r; changed[i * 3 + 1] = c.g; changed[i * 3 + 2] = c.b; }
    colours.same_for(changed.data(), 512); for (std::size_t i = 0; i < 512; ++i) palette[i] = dot_at(&changed[i * 3]);

    // Both only where they are needed; `over` holds what lies on top of everything.
    auto& image = l.ground_image; image.resize(width, height); bool any_over = false; int wrong = 0; const int from_x = scene ? 0 : l.left, until_x = scene ? width : l.left + normal; const bool more = &game != &added && game.rgb != added.rgb;
    const auto put_over = [&](int x, int y, Dot c) { if (!any_over) { l.over.resize(width, height); any_over = true; } l.over.row(y)[x] = c; };
    // An added dot can have the colour that was there before. It belongs to the bar or the number all the same, or its edge gets a hole.
    const auto added_at = [&](int x, int y) { const auto i = (std::size_t(y) * std::size_t(width) + std::size_t(x)) * 3; return std::memcmp(&game.rgb[i], &added.rgb[i], 3) != 0; };
    const auto beside_added = [&](int x, int y) { return (x > 0 && added_at(x - 1, y)) + (x + 1 < width && added_at(x + 1, y)) + (y > 0 && added_at(x, y - 1)) + (y + 1 < height && added_at(x, y + 1)) >= 2; };
    // Where the real picture isn't what the layers say (a film blacks out lines for its text), figures end there: not only at the dots that
    // differ but also beside them, for a dark dot of a figure is black either way, and its smoothed edge would show.
    std::vector<std::uint8_t> not_so(std::size_t(width) * std::size_t(height));
    for (int y = 0; y < height; ++y) {
        const auto at = std::size_t(y) * std::size_t(width); const auto* ground = l.row(y); const auto* seen = &l.seen[at]; const auto* was = &game.rgb[at * 3];
        for (int x = from_x; x < until_x; ++x) if (const int tile = ground[x]; tile != Layers::unknown) {
            const int who = seen[x]; const auto number = std::size_t(who && (who & 0x8000 || !tile) ? who & 0x1FF : tile);
            if (dot_at(was + x * 3) != plain[number]) not_so[at + std::size_t(x)] = 1;
        }
    }
    // Lines that a film has blacked out: what isn't so there all has one colour. Then nothing that is hidden may be left under the letters,
    // or its colour would show at their rounded edges.
    std::vector<std::uint8_t> blacked(std::size_t(height) + 1);
    for (int y = 0; y < height; ++y) {
        const auto at = std::size_t(y) * std::size_t(width); int count = 0; Dot one = 0; bool same = true;
        for (int x = from_x; x < until_x && same; ++x) if (not_so[at + std::size_t(x)]) { const Dot c = dot_at(&game.rgb[(at + std::size_t(x)) * 3]); if (!count++) one = c; same = c == one; }
        if (same && count >= 16) blacked[std::size_t(y)] = 1;
    }
    for (int y = 1; y + 1 < height; ++y) if (!blacked[std::size_t(y)] && blacked[std::size_t(y - 1)] && blacked[std::size_t(y + 1)]) blacked[std::size_t(y)] = 1;
    const auto near_wrong = [&](int x, int y) {
        for (int v = std::max(y - 2, 0); v <= std::min(y + 2, height - 1); ++v) for (int u = std::max(x - 2, 0); u <= std::min(x + 2, width - 1); ++u) if (not_so[std::size_t(v) * std::size_t(width) + std::size_t(u)]) return true;
        return false;
    };
    for (int y = 0; y < height; ++y) {
        const auto at = std::size_t(y) * std::size_t(width); const auto *was = &game.rgb[at * 3], *with = &added.rgb[at * 3], *is = &finished.rgb[at * 3]; const auto* ground = l.row(y); const auto* seen = &l.seen[at]; auto* to = image.row(y);
        for (int x = from_x; x < until_x; ++x) {
            const int tile = ground[x], who = seen[x]; const Dot now = dot_at(is + x * 3); if (tile == Layers::unknown) { to[x] = now; if (who) l.take_away(x, y); continue; }
            const bool visible = who && (who & 0x8000 || !tile); const auto number = std::size_t(visible ? who & 0x1FF : tile); const Dot before = dot_at(was + x * 3);
            if (more && (before != dot_at(with + x * 3) || beside_added(x, y))) { put_over(x, y, now); to[x] = palette[std::size_t(tile)]; continue; }
            if (before != plain[number]) { ++wrong; to[x] = now; if (who) l.take_away(x, y); continue; }
            if (who && (blacked[std::size_t(y)] || near_wrong(x, y))) { to[x] = now; l.take_away(x, y); continue; }
            if (!visible) { to[x] = now; continue; }
            if (now == palette[number]) to[x] = palette[std::size_t(tile)]; else { to[x] = now; l.take_away(x, y); }      // letters that the window draws itself
        }
    }
    // Another way of making pictures than the one known here.
    if (wrong * 5 > (until_x - from_x) * height) return of(finished, resolution, style, unsigned(scene ? width : normal));
    if (!scene && width > normal) for (int y = 0; y < height; ++y) { Dot* r = image.row(y); std::fill_n(r, l.left, r[l.left]); std::fill_n(r + l.left + normal, width - l.left - normal, r[l.left + normal - 1]); }
    image.extend(); l.colour_figures(palette); const Canvas canvas{shown_.rgb.data(), int(shown_.width), int(shown_.height)};
    l.draw(painter_, canvas, 0, 0, [](int) { return 0; }); if (any_over) { l.over.extend(); painter_.draw(l.over, 0, 0, 0, 0, canvas); }
    if (!scene) sides(finished, normal);
    // Developer check (--port-setting check=1): with "Sharp squares" it has to be the real picture.
    if (painter_.style() == PixelStyle::sharp && input.setting("check").value_or(0)) for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x)
        counts.differ += std::memcmp(&shown_.rgb[(std::size_t(y * n) * shown_.width + std::size_t(x * n)) * 3], &finished.rgb[std::size_t(y * width + x) * 3], 3) != 0;
    ++counts.layered; counts.patched += wrong; counts.ns += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - began).count(); return shown_;
}

void BetweenPictures::fine(const pce::DesktopFrameInput& now, double at, LayerPainter& painter, pce::VideoFrame& out) {
    const int n = painter.scale(), wide = int(wide_width(now)), normal = int(now.guest.width), high = int(now.guest.height);
    if (!layers_ || layers_of_ != newest_.sequence || layers_->width != wide) {
        if (!layers_) layers_ = std::make_shared<Layers>();
        auto& l = *layers_; layers_of_ = newest_.sequence; const auto& video = *now.video_state(); std::array<Dot, 512> palette; for (std::size_t i = 0; i < 512; ++i) { const auto c = colour(video.palette[i]); palette[i] = dot_of(c.r, c.g, c.b); }
        l.read(now, wide, Scene{newest_.scene->x, newest_.scene->y}, longest_step + 1, &newest_.beside, &own_, &more_);
        l.ground_image.resize(wide + 2 * l.margin, high + 2 * l.margin);
        for (int y = 0; y < l.ground_image.height; ++y) { const auto* from = l.row(y - l.margin) - l.margin; auto* to = l.ground_image.row(y); for (int x = 0; x < l.ground_image.width; ++x) to[x] = from[x] < 0 ? solid : palette[std::size_t(from[x])]; }
        l.ground_image.extend(); l.colour_figures(palette);
    }
    out.width = unsigned(wide * n); out.height = unsigned(high * n); out.pixel_scale = unsigned(n); out.text = nullptr;
    out.display_aspect = wide > normal ? double(wide) / normal * 4 / 3 : now.guest.display_aspect; out.rgb.resize(std::size_t(out.width) * out.height * 3);
    const auto back = [&](int step) { return int(std::lround((1 - at) * step * n)); };
    layers_->draw(painter, {out.rgb.data(), int(out.width), int(out.height)}, back(ground_.x), back(ground_.y), back);
    const auto& displayed = now.video_state()->line_displayed; const int left = (wide - normal) / 2;      // the frame above and below stays where it is
    for (int y = 0; y < high; ++y) if (!displayed[std::size_t(y)]) for (int j = 0; j < n; ++j) for (int x = 0; x < normal * n; ++x)
        std::memcpy(&out.rgb[(std::size_t(y * n + j) * out.width + std::size_t(left * n + x)) * 3], &now.guest.rgb[(std::size_t(y) * now.guest.width + std::size_t(x / n)) * 3], 3);
}

} // namespace ed
