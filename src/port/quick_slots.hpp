// Quick saves: twelve places, each a state of the whole machine (written by the
// host) with a note beside it that the menu shows. The note is an ordinary
// picture file (.ppm) whose comments say where and when.
// Also the strip of small pictures that shows while going back in time.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace ed::quick {

inline constexpr int slots = 12, note_width = 128, note_height = 120;
// The first one keeps the name from when it was the only one.
inline std::string file(int slot, const char* kind) {
    if (slot <= 1) return std::string("quick.") + kind;
    char name[24]; std::snprintf(name, sizeof name, "slot-%02d.", slot); return name + std::string(kind);
}
inline std::string state_file(int slot) { return file(slot, "pcec"); }
inline std::string note_file(int slot) { return file(slot, "ppm"); }
inline constexpr const char* where_you_quit = "resume.pcec";

struct Picture { int width = 0, height = 0; std::vector<std::uint8_t> dots; };        // red, green, blue
struct Note { std::string place, when; std::optional<int> minutes; Picture picture; };

// Every dot is the average of the ones it stands for.
inline Picture shrink(const std::vector<std::uint8_t>& dots, int width, int height, int to_width = note_width, int to_height = note_height) {
    Picture small{to_width, to_height, {}};
    if (width < 1 || height < 1 || dots.size() != std::size_t(width) * std::size_t(height) * 3) return {};
    small.dots.reserve(std::size_t(to_width * to_height * 3));
    for (int y = 0; y < to_height; ++y) for (int x = 0; x < to_width; ++x) {
        const int left = x * width / to_width, right = std::max(left + 1, (x + 1) * width / to_width), top = y * height / to_height, bottom = std::max(top + 1, (y + 1) * height / to_height);
        for (int colour = 0; colour < 3; ++colour) {
            int sum = 0;
            for (int v = top; v < bottom; ++v) for (int u = left; u < right; ++u) sum += dots[std::size_t((v * width + u) * 3 + colour)];
            small.dots.push_back(std::uint8_t(sum / ((right - left) * (bottom - top))));
        }
    }
    return small;
}

inline bool write_note(const std::filesystem::path& path, const Note& note) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "P6\n# place " << note.place << "\n# when " << note.when << '\n';
    if (note.minutes) out << "# minutes " << *note.minutes << '\n';
    out << note.picture.width << ' ' << note.picture.height << "\n255\n";
    out.write(reinterpret_cast<const char*>(note.picture.dots.data()), std::streamsize(note.picture.dots.size()));
    return bool(out.flush());
}
// Whatever can be read of it. A note that is missing or damaged is no reason not to load.
inline Note read_note(const std::filesystem::path& path) {
    Note note; std::ifstream in(path, std::ios::binary); std::string line;
    if (!std::getline(in, line) || line != "P6") return note;
    while (std::getline(in, line) && !line.empty() && line[0] == '#') {
        if (line.starts_with("# place ")) note.place = line.substr(8, 24);
        else if (line.starts_with("# when ")) note.when = line.substr(7, 16);
        else if (line.starts_with("# minutes ")) { int minutes = 0; if (std::istringstream(line.substr(10)) >> minutes && minutes >= 0) note.minutes = minutes; }
    }
    Picture picture; std::istringstream size(line);
    if (size >> picture.width >> picture.height && picture.width > 0 && picture.height > 0 && picture.width <= 512 && picture.height <= 512 && std::getline(in, line) && line == "255") {
        picture.dots.resize(std::size_t(picture.width * picture.height * 3));
        if (in.read(reinterpret_cast<char*>(picture.dots.data()), std::streamsize(picture.dots.size()))) note.picture = std::move(picture);
    }
    return note;
}

enum class Holds { nothing, usable, other_version };
inline std::string label(int slot, bool current, Holds holds, const Note& note) {
    std::string text = (slot < 10 ? " " : "") + std::to_string(slot) + (current ? "* " : "  ");
    if (holds == Holds::nothing) return text + "-";
    return text + (note.place.empty() ? "Saved" : note.place).substr(0, 24);
}
inline std::string time_played(int minutes) { char text[16]; std::snprintf(text, sizeof text, "%d:%02d", minutes / 60, minutes % 60); return text; }
inline std::vector<std::string> lines(Holds holds, const Note& note) {            // below the picture, 16 letters each
    if (holds == Holds::nothing) return {"Empty"};
    std::vector<std::string> out;
    if (!note.when.empty()) out.push_back(note.when);
    if (note.minutes) out.push_back("Played " + time_played(*note.minutes));
    if (holds == Holds::other_version) { out.push_back("From another"); out.push_back("version"); }
    return out;
}

// ---- going back in time: the moments around the chosen one, at the bottom of the picture.
// `moment(i)` gives a picture (width, height, rgb), or null; i < 0 is earlier.
template <class Moment> void draw_strip(std::vector<std::uint8_t>& dots, int width, int height, Moment moment) {
    constexpr int side = 2, gap = 4; const int wide = 44, high = 33, step = wide + gap, top = height - high - 8;
    if (top < 0 || width < wide * 3 || dots.size() != std::size_t(width) * std::size_t(height) * 3) return;
    const auto dot = [&](int x, int y, const std::uint8_t* colour) { if (x >= 0 && x < width && y >= 0 && y < height) std::copy_n(colour, 3, dots.begin() + std::ptrdiff_t(y * width + x) * 3); };
    for (int y = top - 5; y < height; ++y) for (int x = 0; x < width; ++x) for (int c = 0; c < 3; ++c) { auto& v = dots[std::size_t((y * width + x) * 3 + c)]; v = std::uint8_t(v / 4); }
    const int each_way = (width / 2 - wide / 2) / step + 1;
    for (int i = -each_way; i <= each_way; ++i) {
        const auto* picture = moment(i); if (!picture || !picture->width || !picture->height) continue;
        const int left = width / 2 - wide / 2 + i * step;
        const auto small = shrink(picture->rgb, int(picture->width), int(picture->height), wide, high); if (!small.width) continue;
        static constexpr std::uint8_t yellow[] = {250, 204, 21}, grey[] = {100, 116, 139};
        for (int y = -side; y < high + side; ++y) for (int x = -side; x < wide + side; ++x) {
            if (x >= 0 && y >= 0 && x < wide && y < high) dot(left + x, top + y, &small.dots[std::size_t((y * wide + x) * 3)]);
            else if (i == 0 || (x >= -1 && y >= -1 && x <= wide && y <= high)) dot(left + x, top + y, i ? grey : yellow);
        }
    }
}

} // namespace ed::quick
