// The next goal of the story for the maps: the place's name, or the game's own hint, and
// the way out of the room that leads there. The search takes up to a tenth of a second, so
// it is done beside the game, and only when something in the story or the room has changed.
#pragma once
#include "../rules/next_goal.hpp"
#include "field_guide.hpp"
#include "settings.hpp"
#include "story_memory.hpp"
#include <chrono>
#include <exception>
#include <functional>
#include <future>
#include <memory>

namespace ed {

class LiveGoal {
public:
    enum Help : unsigned { off, own_hint, name, way };
    using Ram = FieldGuide::Ram;
    struct Now { bool known = false; int area = 0, room = 0, place = -1; goal::World::Route route; };
    Now now;
    unsigned changes = 0;                                            // goes up whenever `now` does

    ~LiveGoal() { if (search_.valid()) search_.wait(); if (loading_.valid()) loading_.wait(); }
    // Reads the scripts of all areas, beside the game. `open` runs over there and gives a
    // function that reads an area of the disc, or nothing.
    bool wants_areas() const { return !asked_for_areas_; }
    void read_areas(std::function<std::function<std::vector<std::uint8_t>(int)>()> open) {
        asked_for_areas_ = true;
        loading_ = std::async(std::launch::async, [open = std::move(open)] {
            auto world = std::make_shared<goal::World>();
            try { const auto read = open(); for (int area = 3; area < 0x60; ++area) if (auto data = read(area); goal::World::is_area(data)) world->add(area, std::move(data)); } catch (const std::exception&) {}      // no disc, no goals
            return world;
        });
    }
    void reset() { asked_.clear(); }

    // Once in a while, while the party walks.
    void look(Ram ram, int area, int room) {
        if (search_.valid()) {
            if (search_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            now = search_.get(); ++changes;
        }
        if (loading_.valid() && loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) world_ = loading_.get();
        if (world_->empty() || steps_.empty()) return;
        std::vector<std::uint8_t> state(ram.begin() + std::ptrdiff_t(memory::stats(first_note)), ram.begin() + std::ptrdiff_t(memory::stats(first_note + notes_size))); state.push_back(std::uint8_t(area)); state.push_back(std::uint8_t(room));
        if (state == asked_) return;
        asked_ = state;
        // Copies of all that the scripts may ask for, since the game goes on meanwhile.
        auto work = std::make_shared<std::vector<std::uint8_t>>(ram.begin() + std::ptrdiff_t(memory::work(0x2000)), ram.begin() + std::ptrdiff_t(memory::work(0x2000) + 0x2000));
        auto stats = std::make_shared<std::vector<std::uint8_t>>(ram.begin() + std::ptrdiff_t(memory::stats(0xE000)), ram.begin() + std::ptrdiff_t(memory::stats(0xE000) + 0x2000));
        auto names = std::make_shared<std::vector<std::uint8_t>>(ram.begin() + (0x6E << 13), ram.begin() + (0x6F << 13));
        search_ = std::async(std::launch::async, [world = world_, steps = steps_, work, stats, names, area, room] {
            const auto byte = [work, stats](int at) { return at >= 0x2000 && at < 0x4000 ? (*work)[std::size_t(at - 0x2000)] : at >= 0xE000 && at < 0x10000 ? (*stats)[std::size_t(at - 0xE000)] : std::uint8_t(0); };
            const auto variable = [names](int number, bool wide) {
                if (number >= (wide ? 0x31 : 0x73)) return 0;
                return (*names)[std::size_t((wide ? 0x826 : 0x740) + number)] | (*names)[std::size_t((wide ? 0x857 : 0x7B3) + number)] << 8;
            };
            Now n; n.known = true; n.area = area; n.room = room;
            const auto step = goal::step_now(steps, [&](int flag) { return (byte(int(first_note) + (flag >> 8) * 0x20 + ((flag & 255) >> 3)) >> (flag & 7) & 1) != 0; });
            if (step) { n.place = steps[*step].place; n.route = world->route({area, room}, steps[*step], byte, variable); }
            return n;
        });
    }

    // From what the party says about it: the last line that names a place, else the last one.
    static std::string hint(Ram game) {
        std::vector<std::uint8_t> ram(game.begin(), game.end());     // side stories have pages of their own there; without them comes the hint
        for (const int side : {82, 112, 117}) ram[memory::stats(first_note + std::uint32_t(side >> 3))] &= std::uint8_t(~(1 << (side & 7)));
        const auto [group, lines] = FieldGuide::scripts(ram).hint(); const story::AreaText text(ram); std::string best; bool named = false;
        for (const int number : lines) { auto all = text.plain(text.prepare(group, number)); const bool names = all.find("<15><07>") != std::string::npos; if (names || !named) best = std::move(all); named |= names; }
        std::string out; bool speaker = best.starts_with("<0e>");    // "Name", a new line, and the words
        for (std::size_t i = 0; i < best.size(); ++i) {
            if (best[i] == '<' && i + 3 < best.size() && best[i + 3] == '>') {
                if (best.compare(i, 4, "<0d>") == 0 && !out.empty() && out.back() != ' ') { out += speaker ? ": " : " "; speaker = false; }
                i += 3;
            }
            else if (best[i] == '^') { while (i + 1 < best.size() && best[i + 1] == '^') ++i; out += "... "; }
            else if (best[i] != ' ' || (!out.empty() && out.back() != ' ')) out += best[i];
        }
        return out;
    }

private:
    static constexpr std::uint32_t first_note = 0xECF4, notes_size = 0x60;
    std::shared_ptr<goal::World> world_ = std::make_shared<goal::World>(); std::vector<goal::Step> steps_ = goal::all_steps(); bool asked_for_areas_ = false; std::future<std::shared_ptr<goal::World>> loading_;
    std::vector<std::uint8_t> asked_; std::future<Now> search_;
};

} // namespace ed
