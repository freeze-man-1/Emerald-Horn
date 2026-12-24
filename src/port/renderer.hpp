// What the window shows besides the original's own picture. The wide picture is
// the toolkit's `render_desktop_frame`, in renderer.cpp as well.
#pragma once
#include <algorithm>
#include "../rules/look.hpp"
#include "../rules/smooth.hpp"
#include "pce/desktop_view.hpp"

namespace ed {
void draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);
void fill_sides(pce::VideoFrame& frame, unsigned guest_width);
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

// The finished picture as the player wants it: `smooth` is the setting, below 2 the
// picture stays exactly what it is. Keeps its own frame, so little is drawn twice.
class FinalPicture {
public:
    const pce::VideoFrame& of(const pce::VideoFrame& frame, unsigned smooth) {
        if (smooth < unsigned(SmoothPicture::least) || !frame.width || !frame.height || frame.pixel_scale != 1) return frame;
        const unsigned scale = std::min(smooth, unsigned(SmoothPicture::most));
        smoother_.draw(frame.rgb, int(frame.width), int(frame.height), int(scale), shown_.rgb);
        shown_.width = frame.width * scale; shown_.height = frame.height * scale; shown_.pixel_scale = scale; shown_.display_aspect = frame.display_aspect;
        return shown_;
    }
private:
    SmoothPicture smoother_; pce::VideoFrame shown_;
};
}
