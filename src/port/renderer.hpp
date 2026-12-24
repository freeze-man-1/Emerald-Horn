// What the window shows besides the original's own picture. The wide picture is
// the toolkit's `render_desktop_frame`, in renderer.cpp as well.
#pragma once
#include <algorithm>
#include "../rules/smooth.hpp"
#include "pce/desktop_view.hpp"

namespace ed {
void draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);
void fill_sides(pce::VideoFrame& frame, unsigned guest_width);
void draw_enemy_hp(const pce::DesktopFrameInput& input, pce::VideoFrame& frame, unsigned how);       // 1 bars, 2 numbers, 3 both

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
