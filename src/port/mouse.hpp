// The mouse. It plays through the pad: what the pointer means becomes buttons that
// are held or tapped, so the game's own rules decide about everything. Only the
// cursor of the menus is put straight on the line under the pointer.
#pragma once
#include "../rules/pointer.hpp"
#include "battle_memory.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace ed {

// Since the last picture. The place is in dots of the game's picture; in widescreen it may be beside it.
struct MouseInput { bool inside = false, moved = false, left = false; int x = 0, y = 0, clicks = 0, right_clicks = 0, wheel = 0; };

class Mouse {
public:
    enum Pad : std::uint8_t { one = 1, two = 2, run = 8 };

    void reset() { tap_ = {}; tap_left_ = gap_ = pressing_ = 0; walking_ = attack_ready_ = follow_ = choose_there_ = false; }

    // Once for every picture; returns the pad's buttons.
    std::uint8_t look(std::span<std::uint8_t> ram, const MouseInput& in) {
        const auto work = [&](int at) -> std::uint8_t& { return ram[memory::work(std::uint32_t(at))]; };
        const auto word = [&](int at) { return work(at) | work(at + 1) << 8; };
        const auto resumes = [&](int task, int bank, int at) { return work(0x266C + task) && work(0x26E0 + task) == bank && (work((task & 1 ? 0x26B9 : 0x2694) + task) == (at & 0xFF)) && work((task & 1 ? 0x26B9 : 0x2694) + task + 1) == at >> 8; };
        const auto waiting_at = [&](int bank, int at) { for (int t = 0; t < tasks; ++t) if (resumes(t, bank, at)) return t; return -1; };
        if (in.clicks) { pressing_ = 0; attack_ready_ = true; }
        if (in.right_clicks) { tap(two); follow_ = false; }
        const bool playing = work(0x3121) != 0xFF || work(0x2643);        // no windows yet and no area

        if (const int menu = resumes(work(0x2091) % tasks, 0x6D, 0x767E) ? work(0x2091) : waiting_at(0x6D, 0x767E); menu >= 0) {
            walking_ = false; in_menu(ram, menu, in); return taps();
        }
        if (!in.inside) { walking_ = false; return taps(); }
        if (work(0x2083) & 1) {
            const int who = ram[memory::attacker];
            if (const int t = waiting_at(0x70, 0x72AA); t >= 0) return std::uint8_t(taps() | frame_over_field(ram, t, in));
            const bool turn = waiting_at(0x6F, 0x6447) >= 0 || waiting_at(0x6F, 0x64AB) >= 0, formation = waiting_at(0x6F, 0x6D22) >= 0;
            if ((turn || formation) && who < combatant_count) return std::uint8_t(taps() | on_the_field(ram, who, in, formation));
            if (in.clicks) tap(one);
            return taps();
        }
        if (waiting_at(0x6F, 0x6D22) >= 0 && ram[memory::attacker] < combatant_count) return std::uint8_t(taps() | on_the_field(ram, ram[memory::attacker], in, true));
        if (!playing) { if (in.clicks) tap(run); return taps(); }                          // the logos, the film and the title
        if (work(0x3121)) { walking_ = false; if (in.clicks) tap(one); return taps(); }    // words, or a page to be read
        return walk(work, word, in);
    }

private:
    static constexpr int tasks = 38;
    std::uint8_t tap_ = 0; int tap_left_ = 0, gap_ = 0, pressing_ = 0; bool walking_ = false, attack_ready_ = false, follow_ = false, choose_there_ = false; int last_way_ = pointer::no_way;

    void tap(std::uint8_t button) { if (tap_left_ || gap_) return; tap_ = button; tap_left_ = 3; gap_ = 3; }
    std::uint8_t taps() { if (tap_left_) { --tap_left_; return tap_; } if (gap_) --gap_; return 0; }

    void in_menu(std::span<std::uint8_t> ram, int menu, const MouseInput& in) {
        const auto work = [&](int at) -> std::uint8_t& { return ram[memory::work(std::uint32_t(at))]; }; const auto stats = [&](int at) { return int(ram[memory::stats(std::uint32_t(at))]); };
        const int start = work(0x3251), count = stats(0xEC54 + start); if (count < 1 || count > 60) return;
        std::vector<pointer::Spot> places; const bool panels = work(0x279E + menu) == 3;
        const int left = work(0x2077) * 8, top = work(0x2078) * 8, right = left + work(0x2079) * 8;
        for (int i = 0; i < count; ++i) {
            const int at = (i * 2 + 1 + start) & 0xFF;
            if (panels) places.push_back({4, ram[memory::in_code(0x6D, std::uint32_t(0x78C2 + i))] * 4}); else places.push_back({left + stats(0xEC54 + at) * 4, top + stats(0xEC55 + at) * 4});
        }
        int here = -1;
        if (in.inside) {
            if (panels) { for (int i = 0; i < count; ++i) if (in.x >= 0 && in.x < 80 && in.y >= places[std::size_t(i)].y && in.y < places[std::size_t(i)].y + 32) here = i; }
            else here = pointer::entry_at(places, right, {in.x, in.y});
        }
        if (here >= 0 && (in.moved || in.clicks)) work(0x2752 + menu) = std::uint8_t(here);
        if (in.clicks && here >= 0) tap(one);
        if (in.wheel) {                                          // a long list moves when the cursor is at its edge
            if (work(0x27C4 + menu) == 1 && !panels) work(0x2752 + menu) = std::uint8_t(in.wheel > 0 ? 0 : count - 1);
            tap(pointer::pad_for(in.wheel > 0 ? 6 : 2));
        }
    }

    struct Field { pointer::Box me; pointer::Spot cell; bool still; };
    // Cells follow at once, the picture takes a while: only somebody who stands tells where the field is.
    static Field field(std::span<const std::uint8_t> ram, int who, int task, const MouseInput& in) {
        const auto work = [&](int at) { return int(ram[memory::work(std::uint32_t(at))]); }; const auto of = [&](int column) { return int(ram[memory::stats(std::uint32_t(column + who))]); };
        const int figure = work(0x298C + task) & 31, x = std::int16_t(work(0x2D01 + figure) | work(0x2D21 + figure) << 8), y = std::int16_t(work(0x2D41 + figure) | work(0x2D61 + figure) << 8);
        const auto down = [](int v) { return v >= 0 ? v / 8 : -((7 - v) / 8); };
        const pointer::Box me{of(0xE817), of(0xE824), of(0xE983), of(0xE990)};
        return {me, {me.x + down(in.x - x), me.y + down(in.y - y)}, (x & 7) == (88 & 7) && (y & 7) == 0};
    }
    std::uint8_t on_the_field(std::span<const std::uint8_t> ram, int who, const MouseInput& in, bool formation) {
        const auto of = [&](int column, int i) { return int(ram[memory::stats(std::uint32_t(column + i))]); };
        if (in.clicks) pressing_ = 12;                           // a short click is one step
        if (pressing_) --pressing_;
        if (!in.left && !pressing_) return 0;
        const int task = of(0xEB4A, who); if (task >= tasks || !(ram[memory::work(std::uint32_t(0x2752 + task))] & 0x80)) { pressing_ = 0; return 0; }      // still walking
        const auto f = field(ram, who, task, in); if (!f.still) return 0;
        if (f.cell.x < 0 || f.cell.y < 0 || f.cell.x >= field_width || f.cell.y >= field_height) return 0;
        if (f.me.holds(f.cell.x, f.cell.y)) { if (in.clicks) tap(one); return 0; }
        std::vector<pointer::Box> friends, enemies;
        for (int i = 0; i < combatant_count; ++i) if (i != who && of(0xE80A, i) && !(of(0xE95C, i) & status::defeated)) (i < party_slots || formation ? friends : enemies).push_back({of(0xE817, i), of(0xE824, i), of(0xE983, i), of(0xE990, i)});
        const auto step = pointer::step_towards(f.me, f.cell, friends, enemies, formation ? 11 : 0);
        if (step.attack) { if (!attack_ready_) return 0; attack_ready_ = false; pressing_ = 0; tap(pointer::pad_for(step.way)); return taps(); }      // one blow for each click
        return pointer::pad_for(step.way);
    }
    // "Orders": the frame comes to the pointer, a click chooses.
    std::uint8_t frame_over_field(std::span<const std::uint8_t> ram, int task, const MouseInput& in) {
        if (in.moved || in.clicks) follow_ = true;
        if (in.clicks) choose_there_ = true;
        if (!follow_) return 0;
        const int who = ram[memory::work(std::uint32_t(0x272C + task))]; if (who >= combatant_count) return 0;
        const auto f = field(ram, who, task, in); if (!f.still) return 0;
        const int x = std::clamp(f.cell.x - f.me.width / 2, 0, field_width - f.me.width), y = std::clamp(f.cell.y - f.me.height / 2, 0, field_height - f.me.height);
        if (x == f.me.x && y == f.me.y) { follow_ = false; if (choose_there_) tap(one); choose_there_ = false; return 0; }
        const int dx = (x > f.me.x) - (x < f.me.x), dy = (y > f.me.y) - (y < f.me.y);
        return pointer::pad_for(pointer::way_to(dx, dy, 0));
    }

    template <class Work, class Word> std::uint8_t walk(Work work, Word word, const MouseInput& in) {
        const int x = std::int16_t(word(0x2068)) * 8 - (std::int16_t(word(0x2046)) * 8 + work(0x2025)), y = std::int16_t(word(0x206A)) * 8 - (std::int16_t(word(0x2048)) * 8 + work(0x2026));
        const int dx = in.x - (x + 8), dy = in.y - (y + 8);
        if (in.clicks) { walking_ = true; pressing_ = 0; last_way_ = pointer::no_way; }
        if (!walking_) return taps();
        ++pressing_;
        if (!in.left && pressing_ > 4) {                         // let go: a short click right beside somebody talks to them
            walking_ = false;
            if (pressing_ < 18 && std::max(std::abs(dx), std::abs(dy)) <= 36) tap(one);
            return taps();
        }
        return std::uint8_t(taps() | pointer::pad_for(last_way_ = pointer::way_to(dx, dy, 8)));
    }
};

} // namespace ed
