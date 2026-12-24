// What happens to the colours of a finished picture: a look (warm, cool, or the
// player's own), a filter that helps colour-blind players, and softer flashes.
#pragma once
#include <array>
#include <cstdint>
#include <istream>
#include <string>
#include <vector>

namespace ed {

// New red, green and blue are mixtures of the old ones; then each goes through a
// curve. All values from 0 to 1.
struct Look {
    std::string name;
    std::array<std::array<float, 3>, 3> mix{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    float brightness = 1, contrast = 1, saturation = 1, gamma = 1;
    std::array<std::vector<float>, 3> curve;         // evenly spaced from dark to light; empty: straight
};
enum BuiltInLook : unsigned { original_colours, warm, cool, vivid, soft, built_in_looks };
const Look& built_in_look(unsigned number);
// Reads the looks of a colours.txt (mods/README.txt describes it). Returns an error message or "".
std::string read_looks(std::istream& in, std::vector<Look>& looks);
// A mod's look is remembered by a number made of its name, so it stays the same when others come and go.
unsigned look_number(const std::string& name);
inline constexpr unsigned last_look_number = 9999;

enum class ColourHelp : unsigned { off, red_weak, green_weak, blue_weak };

using Colour3 = std::array<std::uint8_t, 3>;
Colour3 apply_look(const Look& look, Colour3 colour);
// Moves the differences that the viewer can't see into ones that he can.
Colour3 help_colours(ColourHelp help, Colour3 colour);

// Both of the above for a whole picture. Colours that were met lately are remembered.
class Colours {
public:
    void choose(const Look& look, ColourHelp help);
    void paint(const std::uint8_t* from, std::uint8_t* to, std::size_t dots);
private:
    struct Known { std::uint32_t from = ~0u; Colour3 to{}; };
    Look look_; ColourHelp help_ = ColourHelp::off;
    std::vector<Known> known_ = std::vector<Known>(4096);
};

// A picture may get brighter only a little at a time, and darker at once. So a
// flash of a few pictures stays faint, however bright it was meant to be and
// however often it comes back, while an ordinary fade is slow enough to pass.
class FlashLimiter {
public:
    static constexpr int step = 7;                   // of 255, for each picture
    static int brightness(const std::uint8_t* dots, std::size_t count);
    // How much of its brightness this picture may keep, 256 being all of it.
    int next(int brightness);
    int last() const { return keep_; }
    void forget() { shown_ = -1; keep_ = 256; }      // the next picture is a new start
private:
    int shown_ = -1, keep_ = 256;
};

} // namespace ed
