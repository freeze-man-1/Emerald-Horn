// What the window shows besides the original's own picture. The wide picture is
// the toolkit's `render_desktop_frame`, in renderer.cpp as well.
#pragma once
#include "pce/desktop_view.hpp"

namespace ed {
void draw_collision_boxes(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);
}
