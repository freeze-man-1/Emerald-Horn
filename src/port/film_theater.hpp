// The film theater: plays one of the game's films from wherever the player is. The host
// keeps the whole machine first and puts it back afterwards (toolkit, headless.cpp); this
// part makes the running game go over to the film, and sees when the film is over.
//
// The game is a chain of programs from the disc: the ordinary one, the films and the small
// games. Each ends with the number of the next, and all pass the same place of the
// loader. There the film is put in, and there its end is seen: when another program is asked for.
#pragma once
#include "../rules/film_list.hpp"
#include "moved_routine.hpp"
#include "quick_slots.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace ed {

class FilmTheater {
public:
    films::Seen seen; std::filesystem::path pictures;                // the folder for the small pictures

    void load(const std::filesystem::path& folder) { if (folder.empty()) return; seen.load(folder / films::Seen::file_name); pictures = folder / "film-pictures"; }

    // ---- while one is shown
    enum class Phase { off, waiting, loading, playing, over };
    Phase phase = Phase::off;
    bool on() const { return phase != Phase::off; }
    bool over() const { return phase == Phase::over; }
    bool shows() const { return phase == Phase::loading || phase == Phase::playing; }      // before that it is still the game's picture
    int film() const { return film_; }
    void start(int film) { film_ = film; phase = Phase::waiting; }
    void stop() { phase = Phase::off; live_ = -1; }                  // a film of the game itself can't be going on

    void forget() { live_ = -1; }                                    // another moment was loaded
    // The one film that never ends by itself.
    void look_at_the_clock(std::uint64_t now) { if (phase == Phase::playing && films::all[film_].last && now > began_ + std::uint64_t(films::all[film_].last)) phase = Phase::over; }
    // Between two pieces of the game. True: nothing goes on here until the host has seen it.
    bool look(pce::Bus& bus, pce::Cpu& cpu) {
        if (phase == Phase::over) return true;
        if (cpu.pc == loader && cpu.mpr[1] == 0xF8) return next_program(bus, cpu);
        if (phase == Phase::waiting && cpu.pc == kernel::waiting && cpu.mpr[2] == 0x68 && cpu.mpr[7] == 0x87 && ordinary(bus)) leave(bus, cpu);
        return false;
    }
    // Walking about, talking, fighting: not in a film, a small game or the title.
    static bool ordinary(const pce::Bus& bus) { const auto* ram = bus.bytes->data(); return ram[memory::in_code(0x68, 0x4000)] == 0x4C && ram[memory::in_code(0x68, kernel::waiting)] == 0xCD && ram[memory::in_code(0x68, 0x40CA)] == 0x48; }

    // ---- the small pictures
    std::filesystem::path picture_file(int film) const { return pictures / (std::string(films::all[film].key) + ".ppm"); }
    bool has_picture(int film) const { std::error_code none; return std::filesystem::exists(picture_file(film), none); }
    // The film that runs now, in the theater or in the game, if this is the moment for its picture. Once each time.
    int wants_picture(std::uint64_t now) {
        const int f = on() ? phase == Phase::playing ? film_ : -1 : live_; if (f < 0 || taken_ || pictures.empty() || now < began_ + std::uint64_t(films::all[f].still)) return -1;
        taken_ = true; return f;
    }
    void keep_picture(int film, const std::vector<std::uint8_t>& dots, int width, int height) const {
        std::error_code none; std::filesystem::create_directories(pictures, none); quick::Note note; note.picture = quick::shrink(dots, width, height, 192, 144); if (note.picture.width) (void)quick::write_note(picture_file(film), note);
    }

    // ---- which ones the player has seen: noted while playing, or known from the story so far
    // The notes of the story are only there while the ordinary program runs; else what they last said counts.
    bool known(int film, const pce::Bus& bus) {
        read_the_story(bus); return seen.has(films::all[film]) || story_[std::size_t(film)];
    }

private:
    static constexpr int loader = 0x3B55;                            // "load program a"
    std::array<bool, films::count> story_{};
    void read_the_story(const pce::Bus& bus) {
        if (!ordinary(bus)) return;
        static const auto steps = goal::all_steps(); const auto* ram = bus.bytes->data(); const bool begun = (ram[memory::work(0x2635)] & ram[memory::work(0x2636)]) != 0xFF;
        const auto noted = [&](int flag) { return (ram[memory::stats(std::uint32_t(0xECF4 + (flag >> 8) * 0x20 + ((flag & 255) >> 3)))] >> (flag & 7) & 1) != 0; };
        for (std::size_t i = 0; i < story_.size(); ++i) story_[i] = begun && films::in_the_story(films::all[i], steps, noted);
    }
    int film_ = -1, live_ = -1; std::uint64_t began_ = 0; bool taken_ = false;

    bool next_program(pce::Bus& bus, pce::Cpu& cpu) {
        const auto* code = bus.bytes->data() + memory::work(0x3B55); if (code[0] != 0x20 || code[1] != 0x07 || code[2] != 0x3C) return false;
        const auto now = bus.vdc.video.sequence(); const int number = cpu.a;
        if (!on()) { read_the_story(bus); live_ = films::of_program(number); began_ = now; taken_ = false; if (live_ >= 0) (void)seen.add(films::all[live_]); return false; }
        const auto& f = films::all[film_];
        if (phase == Phase::playing) { if ((f.then && number == f.then) || (number == f.program && now < began_ + 2)) return false; phase = Phase::over; return true; }
        cpu.a = std::uint8_t(f.program); phase = Phase::playing; began_ = now; taken_ = false; return false;      // also if the game was about to load something else
    }
    // As the script's command for films does it: what goes along, and then out.
    void leave(pce::Bus& bus, pce::Cpu& cpu) {
        auto* ram = bus.bytes->data(); const int program = films::all[film_].program; int entry = 0;
        const auto stats = [&](int at) -> std::uint8_t& { return ram[memory::stats(std::uint32_t(at))]; };
        for (std::uint32_t i = 0; i < 0x1C; i += 2) if (ram[memory::in_code(0x6E, 0x740E + i)] == program) entry = ram[memory::in_code(0x6E, 0x740F + i)];
        ram[memory::work(0x261F)] = std::uint8_t(entry); for (int i = 0; i < 3; ++i) stats(0xFFD1 + i) = stats(0xE7AE + i);
        stats(0xFFD0) = 2; stats(0xFFD8) = 0; stats(0xFFD9) = stats(0xFFDA) = 1;
        for (auto& colour : bus.vce.palette) colour = 0;             // the story, too, goes to black before a film
        cpu.a = std::uint8_t(program); cpu.pc = 0x40CA; phase = Phase::loading;
    }
};

} // namespace ed
