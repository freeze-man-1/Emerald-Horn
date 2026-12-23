// Puts the port's own drawing (../rules/picture.hpp) in the place of the
// toolkit's imitation of the graphics chip. The toolkit still keeps the screen's
// clock, because the game waits for it: when a line begins, it asks here for the
// line's dots. In mode `original` it draws by itself, for comparison.
#pragma once
#include "../rules/picture.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <cstdlib>

namespace ed {

class Picture : public pce::PictureEngine {
public:
    unsigned all_figures = 0;                // setting: no limit for pieces in a line

    static Picture& instance() { static Picture one; return one; }

    // Returns false for modes the game never uses; the toolkit draws those.
    bool line(const pce::Vdc& chip, const pce::PictureLine& l, std::span<std::uint16_t> dots) override {
        if (theirs_only_ || (l.mode & 3) == 3 || (l.mode >> 2 & 3) == 1) return false;
        screen::View view;
        view.scroll_x = l.scroll_x; view.scroll_y = l.scroll_y;
        view.places_across = l.mode >> 4 & 2 ? 128 : l.mode >> 4 & 1 ? 64 : 32; view.places_down = l.mode & 0x40 ? 64 : 32;
        view.background = l.control & 0x80; view.figures = l.control & 0x40; view.pieces_in_a_line = all_figures ? 0 : 16;
        screen::draw_line({*chip.vram, chip.satb, {}}, view, int(l.row), dots);
        if (checking_) check(chip, l, dots);
        return true;
    }
    ~Picture() override { if (checking_) std::fprintf(stderr, "picture: %lld lines drawn, %lld differ from the toolkit's\n", lines_, wrong_); }

private:
    bool theirs_only_ = std::getenv("ED_TOOLKIT_PICTURE") != nullptr;    // for tests: the same game, drawn by the toolkit
    bool checking_ = std::getenv("ED_PICTURE_CHECK") != nullptr; long long lines_ = 0, wrong_ = 0;
    void check(const pce::Vdc& chip, const pce::PictureLine& l, std::span<const std::uint16_t> dots) {
        std::array<std::uint16_t, 1024> theirs; const auto want = std::span(theirs).first(dots.size());
        pce::render_scanline_indices(chip, l.row, l.scroll_x, l.scroll_y, l.control, l.mode, want, true);
        ++lines_;
        if (!std::equal(dots.begin(), dots.end(), want.begin()) && ++wrong_ < 20) {
            std::size_t x = 0; while (dots[x] == want[x]) ++x;
            std::fprintf(stderr, "picture: line %u dot %zu is %03x, drawn %03x (frame %llu)\n", l.row, x, want[x], dots[x], static_cast<unsigned long long>(chip.video.sequence()));
        }
    }
};

} // namespace ed
