// The parts between the big ones: telling messages, the script engine's
// waiting, and (in minigame_routines.hpp) the two mini games.
#pragma once
#include "live_routine.hpp"
#include "letter_routines.hpp"
#include "script_routines.hpp"
#include "minigame_routines.hpp"
#include "film_effects.hpp"
#include "rewritten_routines.hpp"
#include "../rules/message.hpp"
#include "settings.hpp"
#include "story_memory.hpp"
#include <array>

namespace ed::glue {

// ---------------------------------------------------------------- messages
namespace place {
using memory::work; using memory::in_code; using memory::stats;
inline constexpr std::uint32_t text_at = work(0x207C), text_kept = work(0x2B59), speed = work(0x2B57), time = work(0x2B58), style = work(0x2B5B), old_style = in_code(0x71, 0x6122),
    keys = work(0x2B5C), arrow_time = work(0x2B5D), letters = work(0x3122), inside = work(0x2B56), next_text = work(0x2B7F), next_number = work(0x2B80), acting = work(0x2B81),
    group = in_code(0x68, 0x5E89), modes = work(0x2081), skipping = work(0x2082), options = work(0x2088), written = stats(0xE78E), pile = stats(0xEB94), pile_height = work(0x208C),
    name_type = work(0x323B), enemy_names = work(0x2640), names = in_code(0x71, 0x6AF6), names_in_japanese = in_code(0x71, 0x6C28), trap = in_code(0x71, 0x65B7), trap_in_japanese = in_code(0x71, 0x65B0), text_bank = in_code(0x68, 0x515A);
}

inline const TextChanges* text_changes = nullptr;                // the player's own wording

class MessageDesk : public MessageWorld {
public:
    MessageDesk(Machine m, letters::Desk& desk) : m(m), d(desk) {}
    Telling load() const {
        Telling t; const auto get = [&](std::uint32_t at) { return d.get(at); };
        t.from = std::uint16_t(d.word_at(place::text_at)); t.style = get(place::style); t.old_style = get(place::old_style); t.speed = get(place::speed); t.time = get(place::time);
        t.keys = get(place::keys); t.letters = get(place::letters); t.inside = get(place::inside); t.pile = get(place::pile_height); t.next_text = get(place::next_text); t.next_number = get(place::next_number);
        if (language::is_japanese()) return t;                       // it has no groups
        t.group = get(place::group); t.after_group = std::uint16_t(d.word_at(place::group + 1)); for (int i = 0; i < 24; ++i) t.spelled[i] = get(place::group + 3 + i);
        return t;
    }
    void save(const Telling& t) {
        d.put(place::text_at, t.from); d.put(place::text_at + 1, t.from >> 8); d.put(place::style, t.style); d.put(place::old_style, t.old_style); d.put(place::speed, t.speed); d.put(place::time, t.time);
        d.put(place::keys, t.keys); d.put(place::letters, t.letters); d.put(place::inside, t.inside); d.put(place::pile_height, t.pile); d.put(place::next_text, t.next_text); d.put(place::next_number, t.next_number);
        if (language::is_japanese()) return;
        d.put(place::group, t.group); d.put(place::group + 1, t.after_group); d.put(place::group + 2, t.after_group >> 8); for (int i = 0; i < 24; ++i) d.put(place::group + 3 + i, t.spelled[i]);
    }

    std::uint8_t text(std::uint16_t at) const override { return d.get(std::uint32_t(at >> 13 == 3 ? d.get(place::text_bank) : m.cpu.mpr[at >> 13]) << 13 | (at & 0x1FFF)); }
    std::array<std::uint8_t, 4> group(std::uint8_t code) const override {
        std::array<std::uint8_t, 4> out; for (int i = 0; i < 4; ++i) out[i] = d.get(memory::in_code(0x71, 0x6E74) + (code - 0x80u) * 4 + i);
        return out;
    }
    std::string own_group(std::uint8_t code) const override { const auto* pack = translation::now; const auto n = std::size_t(code - 0x80); return pack && n >= pack->letters.size() && n - pack->letters.size() < pack->groups.size() ? pack->groups[n - pack->letters.size()] : std::string(); }
    std::uint16_t spelled_place() const override { return 0x5E8C; }
    std::uint16_t write_down(const std::string& s) override {
        for (std::size_t i = 0; i <= s.size(); ++i) d.put(place::written + std::uint32_t(i), i < s.size() ? std::uint8_t(s[i]) : 0);
        return 0xE78E;
    }
    void remember(std::uint8_t at, std::uint8_t value) override { d.put(place::pile + at, value); }
    std::uint8_t recall(std::uint8_t at) const override { return d.get(place::pile + at); }
    bool name(int who, std::string& out) const override {
        if (who >= 0x7E) {                                       // whoever acts in a battle
            const int fighter = d.get(place::acting);
            if (fighter >= 5 && fighter < 13) {                  // enemies have a line of the area's text
                const int line = d.get(memory::stats(0xE9D1) + std::uint32_t(fighter)); auto trap = language::is_japanese() ? place::trap_in_japanese : place::trap;
                if (line == 0xFF) { while (const auto c = d.get(trap++)) { out += char(c); if (out.size() > 40) return false; } translate(out); return true; }
                const int group = d.get(place::enemy_names); d.put(memory::work(0x20AB), group);
                const story::AreaText text({m.bus.bytes->data(), m.bus.bytes->size()});
                out = text.prepare(group, line);
                if (translate(out)) return out.size() < 60;
                if (text_changes && !text_changes->empty() && !language::is_japanese()) if (const auto* other = text_changes->find(text.plain(out))) out = *other;
                return out.size() < 60;
            }
            who = fighter < 5 ? d.get(memory::stats(memory::type) + (who == 0x7F ? d.get(memory::marching_order + fighter) : fighter)) : 0;
        } else if (who >= 0x0E) who = d.get(place::name_type);
        auto at = language::is_japanese() ? place::names_in_japanese : place::names;
        for (int skip = who < 0x10 ? who : 0; skip > 0;) if (!d.get(at++)) --skip;
        while (const auto c = d.get(at++)) { out += char(c); if (out.size() > 40) return false; }
        translate(out); return true;
    }
    bool translate(std::string& text) const { const auto* other = story::other_words({m.bus.bytes->data(), m.bus.bytes->size()}, text); if (other) text = *other; return other; }
    Number number(int which) const override {
        const auto part = [&](int at) { return d.get(memory::stats(at) + std::uint32_t(which & 0xFF)); };
        return {std::uint32_t(part(0xEDBA) | part(0xEDC3) << 8 | part(0xEDCC) << 16), part(0xEDD5)};
    }
    std::uint16_t listed_text(int which) const override {
        const auto at = std::uint16_t(d.get(memory::stats(0xEDDE) + std::uint32_t(which & 0xFF)) | d.get(memory::stats(0xEDE4) + std::uint32_t(which & 0xFF)) << 8);
        if (translation::now) if (auto text = story::whole_text([&](int place) { return this->text(std::uint16_t(place)); }, at); translate(text) && text.size() < 250) return const_cast<MessageDesk*>(this)->write_down(text);
        return at;
    }

    bool letter(std::uint8_t code, const Telling& t) override {
        choose(code, t);
        if (t.font() == Telling::none) return true;
        const bool free = at_any_place();
        if (t.font() == Telling::small) return free ? letters::put_small_letter(d) : letters::type_small_letter(d);
        d.put(memory::narrow_font, t.font() == Telling::narrow);
        return free ? letters::type_letter(d) : letters::type_letter_in_dialogue(d);
    }
    int width(std::uint8_t code, const Telling& t) override {
        const auto get = [&](std::uint32_t at) { return d.get(at); };
        if (!letters::has_font(get, t.font())) return -1;
        choose(code, t);
        return letters::width_of(get, code, t.font(), t.bold());
    }
    bool new_line() override { return letters::new_line_unless_empty(d); }
    bool empty_window() override { return letters::clear_window(d); }
    void move_pen(int columns, int lines) override {
        for (const auto at : {memory::pen_x, memory::screen_x}) if (columns) d.put(at, d.get(at) + columns);
        for (const auto at : {memory::pen_y, memory::screen_y}) if (lines) d.put(at, d.get(at) + lines);
    }
    void pen_column(int to) override { d.put(at_any_place() ? memory::screen_x : memory::pen_x, to); }
    void pen_line(int to) override { d.put(at_any_place() ? memory::screen_y : memory::pen_y, to); }
    bool fits(int dots) const override {
        const auto window = d.window(); const int x = d.get(memory::pen_x) * 4 + d.get(memory::pen_rest);
        if (window.width > 32) return true;                      // wider than the picture: the original doesn't look
        if (window.width < 3 || x > 255) { d.odd = true; return true; }
        return word_fits(x, dots, window.width, window.width == 30 && window.height == 9 && d.get(memory::line_start) == 2);
    }
    void colour(int number) override {                           // kept in the instructions that paint; one is skipped if its bit is off
        const auto now = memory::in_code(0x6C, 0x6241), before = memory::in_code(0x6C, 0x623F);
        if (number < 0) number = d.get(before);
        d.put(before, d.get(now)); d.put(now, number);
        for (const int at : {0x6210, 0x621D, 0x622A}) { d.put(memory::in_code(0x6C, at), number & 1 ? 0 : 3); number >>= 1; }
    }
    void sleep(int frames) override { d.put(memory::work(0x2706) + d.get(memory::work(0x202C)), frames); }
    int errand = 0;                                              // a routine of the original's
    void window(int left, int top, int width, int height, bool for_text) override {
        d.put(memory::window_left, left); d.put(memory::window_top, top); d.put(memory::window_width, width); d.put(memory::window_height, height); errand = for_text ? 0x4985 : 0x4978;
    }
    void close_window() override { errand = 0x4990; }
    void mark_choice() override {
        const int menu = d.get(memory::menu_number); const auto list = memory::menu_choices + menu; const int count = d.get(list);
        d.put(list, count + 1);
        const int at = (count * 2 + 1 + menu) & 0xFF;
        d.put(memory::menu_choices + at, d.get(memory::pen_x)); d.put(memory::menu_choices + at + 1, d.get(memory::pen_y));
    }
    bool japanese() const override { return language::is_japanese(); }
    bool japanese_letter(std::uint8_t first, std::uint8_t second, const Telling& t) override { return letters::in_japanese::letter(d, first, second, t.font(), t.bold(), at_any_place()); }
    bool waits_for_keys() const override { return !language::is_japanese() || !(d.get(place::modes) & 0x80) || !(d.get(place::options) & 1); }
    bool only_measuring() const override { return !language::is_japanese() && d.get(memory::only_measuring); }
    bool at_any_place() const override { return d.get(memory::window_modes) & 8; }
    bool own_speed() const override { return !(d.get(place::modes) & 0x80) || (d.get(place::options) & 1); }
private:
    Machine m; letters::Desk& d;
    void choose(std::uint8_t code, const Telling& t) { d.put(memory::letter, code); d.bits(memory::text_modes, letters::bold, t.bold()); }
};

// Tells as much of the message as this frame has time for. What happens then
// (the next frame, a key, the end) is decided by "text stops".
inline bool tell(Machine m) {
    if (!m.bus.vdc.enabled || m.cpu.mpr[1] != 0xF8 || m.cpu.mpr[7] != 0x87) return false;
    m.bus.sync_now(m.cpu);
    if (!picture_memory_ready(m)) return false;
    // The player's wish. Lines with a voice keep their pace, and so do pauses the writers put in.
    const bool spoken = (m.get(0x2081) & 0x80) && (m.get(0x2088) & 1);                // voices can be switched off
    if (!spoken) speech_cut = false;
    const bool at_once = (extras().instant_text && !spoken) || speech_cut;
    const int time_for_one = language::is_japanese() ? 16 : 8;
    for (int steps = 0; steps < 300; ++steps) {
        letters::Desk desk(m.bus); MessageDesk world(m, desk); auto telling = world.load();
        Told told = Told::more;
        if (!(desk.get(place::skipping) & 0x40) && telling.speed && !at_once) { if (telling.time < time_for_one) told = Told::pause; else telling.time -= std::uint8_t(time_for_one); }
        if (told != Told::pause) told = Storyteller(world, telling).step();
        if (told != Told::unable) world.save(telling);
        if (told == Told::unable || !desk.finish_work(m.bus)) return steps > 0;      // the original does this step
        if (desk.looked()) { m.put(0x20F7, desk.port); m.video(0, desk.port); }
        m.cpu.p &= std::uint8_t(~pce::T); m.spend(40);
        if (told == Told::errand) { call(m, world.errand, 0x5093); return true; }
        if (told != Told::more || telling.keys) { m.flag(pce::C, told == Told::over); m.cpu.pc = 0x5099; return true; }
    }
    return true;                                                 // still at 5093: goes on from there
}

// The sign that a key is awaited: a figure of its own below the window, more to the left if the line is empty.
inline bool place_sign(Machine m) {
    const int sign = m.cpu.a; const bool empty = m.get(0x2073) == m.get(0x311B);
    m.put(0x2B5C, sign); m.cpu.y = std::uint8_t(sign);
    m.put(0x2D41 + sign, (m.get(0x2078) * 2 + m.get(0x2074)) * 4 + 12 - (empty ? 16 : 0));
    m.put(0x2D01 + sign, (m.get(0x2079) / 2 + m.get(0x2077)) * 8);
    m.spend(90); m.go_back();
    return true;
}
inline bool remove_sign(Machine m) { m.cpu.a = m.get(0x2B5C); m.put(0x2B5C, 0); m.cpu.pc = 0x5C11; m.spend(20); return true; }     // takes the figure off the stage

inline bool stir(Machine m) {                                    // random numbers, in every frame
    if (m.get(0x5EBC)) return false;                             // the developers' own display
    m.put(0x2249, m.get(0x2249) + 1); m.spend(30); m.go_back();
    return true;
}

inline constexpr std::array<Routine, 0> table{};
inline constexpr auto message_table = std::to_array<LiveRoutine>({
    {"message", 0x68, 0x5093, {0x20,0x87,0x48,0x2C,0x00,0x60,0xB0,0x50}, tell},
    {"place sign",  0x71, 0x6297, {0x8D,0x5C,0x2B,0xA8,0xA5,0x78,0x0A,0x18}, place_sign},
    {"remove sign", 0x71, 0x62C0, {0xAD,0x5C,0x2B,0x9C,0x5C,0x2B,0x4C,0x11}, remove_sign},
    {"stir",        0x71, 0x7F3B, {0xEE,0x49,0x22,0x20,0x57,0x79,0x60,0xFF}, stir, true},
});
template <std::size_t... n> constexpr auto together(const std::array<LiveRoutine, n>&... tables) {
    std::array<LiveRoutine, (n + ...)> all{}; auto to = all.begin();
    ((to = std::copy(tables.begin(), tables.end(), to)), ...);
    return all;
}
inline constexpr auto live_table = together(message_table, script_table, minigame::shared_table, minigame::slot_table, minigame::shooting_table, films::figure_table, films::effect_table);
} // namespace ed::glue
