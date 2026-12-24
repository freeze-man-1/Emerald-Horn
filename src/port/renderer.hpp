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
#include "../rules/smooth.hpp"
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
    Letter letter(char32_t c) const { const auto it = others.find(c); return it != others.end() ? it->second : letters[std::size_t(c < ' ' || c > '~' ? 0 : c - ' ')]; }
};
void draw_explanation(pce::VideoFrame& frame, unsigned guest_width, const Explanation& text, bool letters = true);
void fill_sides(pce::VideoFrame& frame, unsigned guest_width);

// Pictures between two of the game's own, while walking about, for screens faster
// than 60 pictures a second. They are drawn from what the graphics chip had in
// memory: the newer picture, with the map and everybody moved back a little.
class BetweenPictures {
public:
    // Once for every pair. False if the older picture should simply stay: nothing
    // moves, something jumped, a battle, a menu or a film, or this drawing would not
    // be the game's picture dot for dot.
    bool prepare(const pce::DesktopFrameInput& before, const pce::DesktopFrameInput& now);
    // `at` 0: the older one, 1: the newer one. `scale` 2 allows half steps.
    void draw(const pce::DesktopFrameInput& now, double at, int scale, pce::VideoFrame& out) const;
    struct Counts { long long pairs = 0, moving = 0, refused = 0, wrong = 0, ns = 0; } counts;      // for tests
private:
    using List = std::array<std::uint16_t, 256>; struct Place { int x, y; };
    struct Known { std::uint64_t sequence = 0, epoch = 0; std::optional<Place> scene; int scroll_x = 0, scroll_y = 0; List beside{}; } newest_;
    bool can_ = false; Step ground_; std::array<Step, sprites_in_list> own_{}, more_{};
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
        number_ = number; if (!paint && keep == 256) return frame;
        shown_.width = frame.width; shown_.height = frame.height; shown_.pixel_scale = frame.pixel_scale; shown_.display_aspect = frame.display_aspect;
        if (paint) { shown_.rgb.resize(frame.rgb.size()); colours_.choose(look, ColourHelp(help)); colours_.paint(frame.rgb.data(), shown_.rgb.data(), frame.rgb.size() / 3); }
        else shown_.rgb = frame.rgb;
        if (keep < 256) { std::uint8_t less[256]; for (int i = 0; i < 256; ++i) less[i] = std::uint8_t(i * keep >> 8); for (auto& v : shown_.rgb) v = less[v]; }
        return shown_;
    }
    void forget() { flashes_.forget(); }
private:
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

// The finished picture as the player wants it: `smooth` is the setting, below 2 the
// picture stays exactly what it is. Keeps its own frame, so little is drawn twice.
class FinalPicture {
public:
    const pce::VideoFrame& of(const pce::VideoFrame& frame, unsigned smooth) {
        if (smooth < unsigned(SmoothPicture::least) || !frame.width || !frame.height || frame.pixel_scale != 1) return frame;
        const unsigned scale = std::min(smooth, unsigned(SmoothPicture::most));
        smoother_.draw(frame.rgb, int(frame.width), int(frame.height), int(scale), shown_.rgb);
        shown_.width = frame.width * scale; shown_.height = frame.height * scale; shown_.pixel_scale = scale; shown_.display_aspect = frame.display_aspect; shown_.text = frame.text;
        return shown_;
    }
private:
    SmoothPicture smoother_; pce::VideoFrame shown_;
};
}
