// What is seen of a dragon attack (../rules/dragon.hpp). The PC Engine game has no pictures for
// it, so the port draws it over the battlefield, after the SNES game's: the party runs off, lights
// circle Atrushan, a glow bursts, and he is a dragon. One blow for every enemy; then fire comes
// from all sides and leaves again as whirling balls (red), or goes round him (silver), or crystals close around one enemy after
// the other (violet), or his likeness flies out and bites them (golden).
// The black one's is not after the SNES game: claws tear the air open, and what is behind swallows them. The dragon himself is the one of the
// opening scene, read from the player's disc, in other colours.
//
// The rules have decided everything before; turn_player.hpp asks next() what to do and lets the
// game wait. Only the party's figures are touched: they stand below the picture meanwhile.
#pragma once
#include "../rules/dragon.hpp"
#include "../rules/stage.hpp"
#include "battle_memory.hpp"
#include "pce/desktop_view.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace ed {
namespace dragon {

inline constexpr int size = 32, pictures = 16, away_facing = 12, facing_us = 4;     // four steps each: right, to us, left, away
struct Picture { std::vector<std::uint8_t> dots; std::array<std::uint16_t, 16> colours{}; bool there() const { return !dots.empty(); } };
inline Picture picture;
void read_picture(const std::vector<std::uint8_t>& area);
// Sectors of the data track. Without them (another disc) the attack has no dragon in it, but works.
template <class Read> void keep_picture(Read read) {
    constexpr std::uint32_t first = 22 * 128 + 2, count = 80; std::vector<std::uint8_t> area;
    try { for (std::uint32_t i = 0; i < count; ++i) { const auto sector = read(first + i); area.insert(area.end(), sector.begin(), sector.end()); } } catch (const std::exception&) { return; }
    read_picture(area);
}

class Show {
public:
    enum What { wait, sound, hurts, over };
    struct Step { What what; int value; };
    struct Hit { int who, damage; };
    // When everything happens, in pictures (60 a second).
    static constexpr int gone = 45, lights = 45, glow = 110, burst = 200, changed = 240, all_red = 290, clear_again = 380, first_blow = 400, blow = 56,
        fire_comes = 40, flash = 12, balls = 90, sparks = 210, whirl = 110, tears = 50, opens = 110, swallows = 96, closes = 44, back_to_him = 34, party_returns = 60, all_back = 100;

    void begin(int which, int who) { *this = {}; was_fighting_ = 1; which_ = which; actor_ = who; on_ = running_ = true; }
    template <class E> void add(const E& e) {
        if (e.cue == Cue::dragon_strikes) strikes.push_back({e.who, e.value});
        if (e.cue == Cue::dragon_breathes) breaths.push_back({e.who, e.value});
        plan_.clear();
    }
    void end() { running_ = leaving = true; clock = 0; done_ = 0; plan_.clear(); }
    bool on() const { return on_; }
    bool running() const { return running_; }
    int which() const { return which_; }
    int actor() const { return actor_; }

    int fire() const { return first_blow + int(strikes.size()) * blow; }
    int storm() const { return fire() + fire_comes; }                 // the flash, then the red air
    int balls_go() const { return storm() + flash * 2; }
    int breath() const { return which_ == violet ? 130 : which_ == golden ? 150 : which_ == black ? 40 : 60; }        // for each enemy
    int lands() const { return which_ == violet ? 72 : which_ == golden ? 90 : 0; }           // when it is hit, after that began
    int first_breath() const { return which_ == violet ? fire() + sparks : which_ == silver ? fire() + whirl : which_ == golden ? fire() + 30 : which_ == black ? fire() + opens : balls_go() + balls; }
    int last() const { return leaving ? all_back : first_breath() + int(breaths.size()) * breath() + (which_ == black ? swallows + closes : 20); }
    bool swallowed(const Hit& h) const { return which_ == black && h.damage; }
    bool is_dragon() const { return on_ && (leaving ? clock < back_to_him : clock >= changed); }

    // What the game has to do now. Sounds and shaking enemies are its own.
    Step next() {
        if (plan_.empty()) plan();
        if (done_ < plan_.size() && plan_[done_].first <= clock) return plan_[done_++].second;
        if (clock < last()) return {wait, 0};
        running_ = false; if (leaving) on_ = false;
        return {over, 0};
    }
    // Once for every picture of the game. Holding button I hurries, as in the rest of the fight.
    void next_picture(std::span<std::uint8_t> ram) {
        if (!on_) return;                                            // everybody is back in place before it ends
        if (!placed_) { for (int i = 0; i < party_slots; ++i) home[std::size_t(i)] = figure(ram, i); placed_ = true; }
        if (running_) clock = std::min(clock + (ram[memory::work(0x2228)] & 1 ? 3 : 1), last());
        const int away = leaving ? (all_back - 6 - clock) * 5 : clock * 4;
        place(ram, std::clamp(away, 0, 180), leaving ? clock < back_to_him + 8 : clock >= changed);
        if (leaving || clock >= last() - closes - 4) for (const auto& h : breaths) if (swallowed(h)) { ram[of_figure(ram, 0x2D41, h.who)] = 300 & 0xFF; ram[of_figure(ram, 0x2D61, h.who)] = 300 >> 8; }
    }

    // Every battle he may do it again. Seen from the fight's beginning only: a state loaded within a fight knows better.
    void new_battle(std::span<std::uint8_t> ram) {
        const int fights = ram[memory::work(0x2083)] & 1; if (fights && was_fighting_ == 0) for (std::uint32_t i = 0; i < party_slots; ++i) ram[memory::stats(0xE976 + i)] &= std::uint8_t(~used);
        was_fighting_ = fights;
    }

    struct Place { int x = 0, y = 0; };
    std::array<Place, party_slots> home{};
    std::vector<Hit> strikes, breaths;
    int clock = 0; bool leaving = false;
private:
    static std::uint32_t of_figure(std::span<const std::uint8_t> ram, int column, int slot) { return memory::work(std::uint32_t(column + ram[memory::work(0x298C + ram[memory::stats(0xEB4A + std::uint32_t(slot))] % 38u)] % 32)); }
    static Place figure(std::span<const std::uint8_t> ram, int slot) {
        const auto word = [&](int low, int high) { return int(std::int16_t(ram[of_figure(ram, low, slot)] | ram[of_figure(ram, high, slot)] << 8)); };
        return {word(0x2D01, 0x2D21), word(0x2D41, 0x2D61)};
    }
    void place(std::span<std::uint8_t> ram, int away, bool he_too) const {
        for (int i = 0; i < party_slots; ++i) {
            if (!ram[memory::stats(0xE80A + std::uint32_t(i))] || ram[memory::stats(0xE95C + std::uint32_t(i))] & 0x80) continue;
            int y = home[std::size_t(i)].y + (i == actor_ ? he_too ? 200 : 0 : away); if (y > 150) y = 300;       // behind the message window, and never below it
            ram[of_figure(ram, 0x2D41, i)] = std::uint8_t(y); ram[of_figure(ram, 0x2D61, i)] = std::uint8_t(y >> 8);
        }
    }
    void plan() {
        const auto at = [&](int when, What what, int value) { plan_.push_back({when, {what, value}}); };
        if (leaving) { at(4, sound, 0x1A); at(all_back + 1, over, 0); return; }
        at(lights, sound, 0x1A); at(burst, sound, 0x1C);
        for (std::size_t i = 0; i < strikes.size(); ++i) { at(first_blow + int(i) * blow, sound, 0x13); at(first_blow + int(i) * blow, hurts, strikes[i].who); }
        at(fire(), sound, 0x1B); if (which_ == red) { at(storm(), sound, 0x1C); at(balls_go(), sound, 0x1B); }
        if (which_ == black) {
            for (int i = 1; i < 4; ++i) at(fire() + i * 9, sound, 0x17);
            at(fire() + tears, sound, 0x1C);
        }
        for (std::size_t i = 0; i < breaths.size(); ++i) {
            const int begins = first_breath() + int(i) * breath(); if (which_ == violet) { at(begins, sound, 0x15); at(begins + 36, sound, 0x1C); }
            if (which_ == golden) { at(begins, sound, 0x16); at(begins + 24, sound, 0x17); at(begins + 54, sound, 0x17); }
            if (which_ == black) { at(begins, sound, breaths[i].damage ? 0x1B : 0x15); continue; }
            at(begins + lands(), sound, 0x13); at(begins + lands(), hurts, breaths[i].who);
        }
        if (which_ == black) at(last() - closes, sound, 0x1C);
        at(last() + 1, over, 0);
    }
    int which_ = 0, actor_ = 0; bool on_ = false, running_ = false, placed_ = false; int was_fighting_ = -1;
    std::vector<std::pair<int, Step>> plan_; std::size_t done_ = 0;
};
inline Show show;

// Over the picture as large as the game's own. Needs what the graphics chip had in memory, to tell the figures from the ground.
void draw(const pce::DesktopFrameInput& input, pce::VideoFrame& frame);

} // namespace dragon
} // namespace ed
