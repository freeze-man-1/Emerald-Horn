// What the window shows besides the original's own picture. The wide picture is
// the toolkit's `render_desktop_frame`, in renderer.cpp as well.
#pragma once
#include <algorithm>
#include "../rules/between.hpp"
#include "../rules/look.hpp"
#include "../rules/translation.hpp"
#include <map>
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <optional>
#include <vector>
#include "../rules/letters.hpp"
#include "../rules/pixel_styles.hpp"
#include "pce/text_layer.hpp"
#include <filesystem>
#include <memory>
#include <span>
#include "pce/desktop_view.hpp"

namespace ed {
void draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);
// Lines at the bottom of the picture, in the game's own narrow letters.
struct Explanation {
    struct Letter { std::array<std::uint8_t, 10> rows{}; int width = 0; };
    std::vector<std::string> lines; std::array<Letter, 95> letters{}; std::map<char32_t, Letter> others;      // UTF-8; others: letters of another language
    int line_height() const { return lines.size() > 2 && !boxed() ? 9 : 10; }        // the letters are ten dots high; a long list of magic needs the room
    // Where it goes: a window of its own in the empty corner below a list, if `list` says
    // so, or else a strip at the bottom. In dots of the game's picture.
    struct Area { int x = 0, y = 0, w = 0, h = 0; }; Area list, box; int guest_width = 256;
    bool boxed() const { return box.w > 0; }
    static constexpr int border = 4;                                                 // as thick as the game's own frame
    Area area(int guest_width, int picture_height) const { return boxed() ? box : Area{0, picture_height - height(), guest_width, height()}; }
    int text_x() const { return boxed() ? box.x + border + 1 : 4; }
    int text_y(int picture_height) const { return boxed() ? box.y + border + 1 : picture_height - height() + 2; }
    int height() const { return int(lines.size()) * line_height() + 3; }
    Letter letter(char32_t c) const { const auto it = others.find(c); return it != others.end() ? it->second : letters[std::size_t(c < ' ' || c > '~' ? 0 : c - ' ')]; }
};
// The strip hides all that is below it, also where both have the same colour. `before`: the picture without it, for FinePicture.
void strip_is_solid(pce::VideoFrame& before, const pce::VideoFrame& with, const Explanation& text);
void draw_explanation(pce::VideoFrame& frame, unsigned guest_width, const Explanation& text, bool letters = true);
void fill_sides(pce::VideoFrame& frame, unsigned guest_width);

struct Layers;                                                       // see fine_picture.cpp

// Pictures between two of the game's own, while walking about, for screens faster
// than 60 pictures a second. They are drawn from what the graphics chip had in
// memory: the newer picture, with the map and everybody moved back a little.
class BetweenPictures {
public:
    // Once for every pair. False if the older picture should simply stay: nothing
    // moves, something jumped, a battle, a menu or a film, or this drawing would not
    // be the game's picture dot for dot.
    bool prepare(const pce::DesktopFrameInput& before, const pce::DesktopFrameInput& now);
    // The same from layers in the chosen style: steps of one small dot.
    void fine(const pce::DesktopFrameInput& now, double at, LayerPainter& painter, pce::VideoFrame& out);
    // `at` 0: the older one, 1: the newer one. `scale` 2 allows half steps.
    void draw(const pce::DesktopFrameInput& now, double at, int scale, pce::VideoFrame& out) const;
    struct Counts { long long pairs = 0, moving = 0, refused = 0, wrong = 0, ns = 0; } counts;      // for tests
private:
    using List = std::array<std::uint16_t, 256>; struct Place { int x, y; };
    struct Known { std::uint64_t sequence = 0, epoch = 0; std::optional<Place> scene; int scroll_x = 0, scroll_y = 0; List beside{}; } newest_;
    bool can_ = false; Step ground_; std::array<Step, sprites_in_list> own_{}, more_{};
    std::shared_ptr<Layers> layers_; std::uint64_t layers_of_ = 0;     // one pair can be shown several times
    Known look(const pce::DesktopFrameInput& input) const;
    void draw(const pce::DesktopFrameInput& now, double at, int scale, bool sides, pce::VideoFrame& out) const;
};
void draw_enemy_hp(const pce::DesktopFrameInput& input, pce::VideoFrame& frame, unsigned how);       // 1 bars, 2 numbers, 3 both

// The colours and the flashes, on the picture as large as the game's own.
class FinalColours {
public:
    // `number` counts the game's pictures: one that is only shown again is no flash.
    const pce::VideoFrame& of(const pce::VideoFrame& frame, const Look& look, unsigned help, bool less_flashing, std::uint64_t number) {
        const bool paint = look.name != built_in_look(original_colours).name || help; int keep = 256;
        if (!less_flashing) flashes_.forget();
        else { if (number != number_) flashes_.next(FlashLimiter::brightness(frame.rgb.data(), frame.rgb.size() / 3)); keep = flashes_.last(); }
        number_ = number; paint_ = paint; keep_ = keep; if (!paint && keep == 256) return frame;
        shown_.width = frame.width; shown_.height = frame.height; shown_.pixel_scale = frame.pixel_scale; shown_.display_aspect = frame.display_aspect;
        if (paint) { shown_.rgb.resize(frame.rgb.size()); colours_.choose(look, ColourHelp(help)); colours_.paint(frame.rgb.data(), shown_.rgb.data(), frame.rgb.size() / 3); }
        else shown_.rgb = frame.rgb;
        if (keep < 256) { std::uint8_t less[256]; for (int i = 0; i < 256; ++i) less[i] = std::uint8_t(i * keep >> 8); for (auto& v : shown_.rgb) v = less[v]; }
        return shown_;
    }
    // What was done to the last picture, for single colours.
    void same_for(std::uint8_t* rgb, std::size_t dots) {
        if (paint_) { std::vector<std::uint8_t> plain(rgb, rgb + dots * 3); colours_.paint(plain.data(), rgb, dots); }
        if (keep_ < 256) for (std::size_t i = 0; i < dots * 3; ++i) rgb[i] = std::uint8_t(rgb[i] * keep_ >> 8);
    }
    void forget() { flashes_.forget(); }
private:
    bool paint_ = false; int keep_ = 256;
    Colours colours_; FlashLimiter flashes_; pce::VideoFrame shown_; std::uint64_t number_ = ~std::uint64_t(0);
};
// The map of the area in memory, for the field guide: `scale` dots of the map for one
// of the picture, from its dot (left, top) on. `seen` says which tiles may be shown.
struct AreaMapView { int width, height; double left, top, scale; std::function<bool(int x, int y)> seen; };
void draw_area_map(const pce::Bus& bus, const std::array<std::uint16_t, 512>& palette, const AreaMapView& view, std::vector<std::uint8_t>& rgb);

inline constexpr std::uint16_t small_digits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111, 0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001010010, 0b111101111101111, 0b111101111001111};      // 3 x 5 dots

// "Letters: smooth outlines": takes the letters out of the picture's dots and hands
// them to the window, which draws them from an outline font (see sharp_letters.cpp).
class SharpLetters {
public:
    // `plain` is the picture before its colours were changed, `coloured` afterwards.
    const pce::VideoFrame& of(const pce::DesktopFrameInput& input, const pce::VideoFrame& plain, const pce::VideoFrame& coloured, const TextNotes& notes, std::span<const std::uint16_t> memory);      // `memory`: the graphics chip's, as it is now
private:
    pce::VideoFrame shown_; std::shared_ptr<const pce::TextLayer> last_;
    std::vector<std::uint8_t> ink_; int ink_width_ = 0; std::vector<LetterFinder::Found> found_;
};
// The same words as draw_explanation, as outlines above its empty strip.
std::shared_ptr<const pce::TextLayer> outline_explanation(const pce::VideoFrame& frame, unsigned guest_width, const Explanation& text);
// The font in the program, or the player's own if the file can be used.
std::shared_ptr<pce::LetterPainter> outline_letters(const std::filesystem::path& own);

// The picture at "Internal resolution": every dot becomes 2 x 2, 3 x 3 or 4 x 4. The
// ground, every figure and what the port adds are scaled on their own and laid over each
// other. Where the layers aren't known, the finished picture is scaled as a whole.
class FinePicture {
public:
    // `resolution` below 2: the picture stays exactly what it is.
    // `game` is the picture as the game made it (with wide sides), `added` the same with bars and
    // explanations, `finished` with its last colours and without the letters that the window draws.
    const pce::VideoFrame& of(const pce::DesktopFrameInput& input, const pce::VideoFrame& game, const pce::VideoFrame& added, const pce::VideoFrame& finished, FinalColours& colours, unsigned resolution, unsigned style);
    const pce::VideoFrame& of(const pce::VideoFrame& finished, unsigned resolution, unsigned style, unsigned middle = 0);      // `middle`: how wide the game's own picture is, if the sides are only light
    LayerPainter& painter(unsigned resolution, unsigned style) { painter_.choose(PixelStyle(style), int(resolution)); return painter_; }
    struct Counts { long long layered = 0, whole = 0, patched = 0, differ = 0, ns = 0; } counts;      // for tests
    const LayerPainter::Counts& painted() const { return painter_.counts; }
private:
    void sides(const pce::VideoFrame& finished, int middle);
    void begin(const pce::VideoFrame& finished, int scale);
    LayerPainter painter_; pce::VideoFrame shown_; std::shared_ptr<Layers> layers_;
};
}
