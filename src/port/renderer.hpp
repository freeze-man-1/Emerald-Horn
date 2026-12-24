// What the window shows besides the original's own picture. The wide picture is
// the toolkit's `render_desktop_frame`, in renderer.cpp as well.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <vector>
#include "../rules/smooth.hpp"
#include "pce/desktop_view.hpp"

namespace ed {
void draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);
void draw_enemy_hp(const pce::DesktopFrameInput& input, pce::VideoFrame& frame, unsigned how);       // 1 bars, 2 numbers, 3 both

// The map of the area in memory, for the field guide: `scale` dots of the map for one
// of the picture, from its dot (left, top) on. `seen` says which tiles may be shown.
struct AreaMapView { int width, height; double left, top, scale; std::function<bool(int x, int y)> seen; };
void draw_area_map(const pce::Bus& bus, const std::array<std::uint16_t, 512>& palette, const AreaMapView& view, std::vector<std::uint8_t>& rgb);

inline constexpr std::uint16_t small_digits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111, 0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001010010, 0b111101111101111, 0b111101111001111};      // 3 x 5 dots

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
