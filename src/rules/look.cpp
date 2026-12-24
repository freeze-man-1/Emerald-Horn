#include "look.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace ed {

const Look& built_in_look(unsigned number) {
    static const std::array<Look, built_in_looks> looks = [] {
        std::array<Look, built_in_looks> l;
        l[original_colours].name = "Original";
        l[warm].name = "Warm"; l[warm].mix = {{{1.04f, .04f, 0}, {.02f, .97f, 0}, {0, .04f, .80f}}};
        l[cool].name = "Cool"; l[cool].mix = {{{.86f, .03f, 0}, {0, .97f, .02f}, {0, .04f, 1.04f}}};
        l[vivid].name = "Vivid"; l[vivid].saturation = 1.35f; l[vivid].contrast = 1.08f;
        l[soft].name = "Soft"; l[soft].saturation = .7f; l[soft].brightness = .9f; l[soft].gamma = 1.1f;
        return l;
    }();
    return looks[number < built_in_looks ? number : 0];
}

unsigned look_number(const std::string& name) {
    std::uint32_t hash = 2166136261u; for (const char c : name) hash = (hash ^ std::uint8_t(c)) * 16777619u;
    return 100 + hash % (last_look_number - 99);
}

std::string read_looks(std::istream& in, std::vector<Look>& looks) {
    std::string line; Look* look = nullptr;
    for (int number = 1; std::getline(in, line); ++number) {
        const auto wrong = [&] { return "colours file: problem on line " + std::to_string(number); };
        line = line.substr(0, line.find('#'));
        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '[') {
            if (line.size() < 3 || line.back() != ']' || line.size() > 18) return wrong();                  // the menu has no room for more
            const auto name = line.substr(1, line.size() - 2);
            if (!std::all_of(name.begin(), name.end(), [](char c) { return c >= ' ' && c < 0x7F; })) return wrong();
            const auto same = std::find_if(looks.begin(), looks.end(), [&](const Look& l) { return l.name == name; });
            if (same != looks.end()) { *same = Look{}; look = &*same; } else { looks.emplace_back(); look = &looks.back(); }        // a later mod wins
            look->name = name; continue;
        }
        const auto equals = line.find('='); if (!look || equals == std::string::npos) return wrong();
        std::string name; std::istringstream(line.substr(0, equals)) >> name;
        std::istringstream text(line.substr(equals + 1)); std::vector<float> values; for (float v; text >> v;) values.push_back(v);
        if (!text.eof() || values.empty()) return wrong();
        const auto percent = [&](float& to, float low, float high) { if (values.size() != 1 || values[0] < low || values[0] > high) return false; to = values[0] / 100; return true; };
        static constexpr const char* colours[] = {"red", "green", "blue"}; bool done = false;
        if (name == "brightness") done = percent(look->brightness, 0, 400);
        else if (name == "contrast") done = percent(look->contrast, 0, 400);
        else if (name == "saturation") done = percent(look->saturation, 0, 400);
        else if (name == "gamma") done = percent(look->gamma, 20, 500);
        else for (std::size_t c = 0; c < 3; ++c) {
            if (name == colours[c]) {
                if (values.size() != 3 || !std::all_of(values.begin(), values.end(), [](float v) { return v >= -400 && v <= 400; })) return wrong();
                for (std::size_t i = 0; i < 3; ++i) look->mix[c][i] = values[i] / 100;
                done = true;
            }
            if (name == std::string(colours[c]) + "_curve" || name == "curve") {
                if (values.size() < 2 || values.size() > 33 || !std::all_of(values.begin(), values.end(), [](float v) { return v >= 0 && v <= 255; })) return wrong();
                look->curve[c].clear(); for (const float v : values) look->curve[c].push_back(v / 255);
                done = true;
            }
        }
        if (!done) return wrong();
    }
    return {};
}

static std::uint8_t to_byte(float v) { return std::uint8_t(std::clamp(v, 0.f, 1.f) * 255 + .5f); }

Colour3 apply_look(const Look& look, Colour3 colour) {
    std::array<float, 3> v{colour[0] / 255.f, colour[1] / 255.f, colour[2] / 255.f}, out;
    const float grey = .299f * v[0] + .587f * v[1] + .114f * v[2];
    for (auto& c : v) c = std::clamp(((grey + (c - grey) * look.saturation) - .5f) * look.contrast + .5f, 0.f, 1.f) * look.brightness;
    for (std::size_t c = 0; c < 3; ++c) {
        out[c] = std::clamp(look.mix[c][0] * v[0] + look.mix[c][1] * v[1] + look.mix[c][2] * v[2], 0.f, 1.f);
        if (look.gamma != 1) out[c] = std::pow(out[c], 1 / look.gamma);
        if (const auto& curve = look.curve[c]; !curve.empty()) {
            const float at = out[c] * float(curve.size() - 1); const auto i = std::min(std::size_t(at), curve.size() - 2);
            out[c] = curve[i] + (curve[i + 1] - curve[i]) * (at - float(i));
        }
    }
    return {to_byte(out[0]), to_byte(out[1]), to_byte(out[2])};
}

// The simulation is Machado, Oliveira and Fernandes, 2009, at full strength; the
// correction is the usual one (Fidaner, Lin and Ozguven, 2005). Both work on
// amounts of light, not on the numbers in the picture.
Colour3 help_colours(ColourHelp help, Colour3 colour) {
    using Matrix = std::array<std::array<float, 3>, 3>;
    static constexpr Matrix seen[] = {
        {{{.152286f, 1.052583f, -.204868f}, {.114503f, .786281f, .099216f}, {-.003882f, -.048116f, 1.051998f}}},
        {{{.367322f, .860646f, -.227968f}, {.280085f, .672501f, .047413f}, {-.011820f, .042940f, .968881f}}},
        {{{1.255528f, -.076749f, -.178779f}, {-.078411f, .930809f, .147602f}, {.004733f, .691367f, .303900f}}}};
    static constexpr Matrix move[] = {
        {{{0, 0, 0}, {.7f, 1, 0}, {.7f, 0, 1}}}, {{{1, .7f, 0}, {0, 0, 0}, {0, .7f, 1}}}, {{{1, 0, .7f}, {0, 1, .7f}, {0, 0, 0}}}};
    if (help == ColourHelp::off || unsigned(help) > 3) return colour;
    const auto& see = seen[unsigned(help) - 1]; const auto& add = move[unsigned(help) - 1];
    std::array<float, 3> light, lost, out;
    for (std::size_t i = 0; i < 3; ++i) { const float v = colour[i] / 255.f; light[i] = v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); }
    for (std::size_t i = 0; i < 3; ++i) lost[i] = light[i] - (see[i][0] * light[0] + see[i][1] * light[1] + see[i][2] * light[2]);
    for (std::size_t i = 0; i < 3; ++i) {
        const float v = std::clamp(light[i] + add[i][0] * lost[0] + add[i][1] * lost[1] + add[i][2] * lost[2], 0.f, 1.f);
        out[i] = v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f;
    }
    return {to_byte(out[0]), to_byte(out[1]), to_byte(out[2])};
}

void Colours::choose(const Look& look, ColourHelp help) {
    if (look.name == look_.name && help == help_) return;
    look_ = look; help_ = help; std::fill(known_.begin(), known_.end(), Known{});
}
void Colours::paint(const std::uint8_t* from, std::uint8_t* to, std::size_t dots) {
    std::uint32_t before = ~0u; Colour3 colour{};
    for (; dots; --dots, from += 3, to += 3) {
        const std::uint32_t now = std::uint32_t(from[0]) << 16 | std::uint32_t(from[1]) << 8 | from[2];
        if (now != before) {
            auto& known = known_[(now * 2654435761u) >> 20];
            if (known.from != now) known = {now, help_colours(help_, apply_look(look_, {from[0], from[1], from[2]}))};
            colour = known.to; before = now;
        }
        to[0] = colour[0]; to[1] = colour[1]; to[2] = colour[2];
    }
}

int FlashLimiter::brightness(const std::uint8_t* dots, std::size_t count) {
    if (!count) return 0;
    std::uint64_t red = 0, green = 0, blue = 0;
    for (std::size_t i = 0; i < count; ++i) { red += dots[i * 3]; green += dots[i * 3 + 1]; blue += dots[i * 3 + 2]; }
    // A picture all in red counts for more than it looks.
    return int(std::max(red * 299 + green * 587 + blue * 114, red * 500) / (count * 1000));
}
int FlashLimiter::next(int brightness) {
    const int most = shown_ < 0 ? 255 : shown_ + step;
    keep_ = brightness > most ? most * 256 / brightness : 256;
    shown_ = std::min(brightness, most);
    return keep_;
}

} // namespace ed
