// Runs the C++ battle rules inside the live game.
//   original: the game's own (recompiled) code decides everything
//   native:   the C++ rules replace it, with optional tuning
//   verify:   the game's code decides, and the C++ answer is checked against it
#pragma once
#include "rewritten_routines.hpp"
#include "turn_player.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace ed {

class LiveRules {
public:
    enum class Mode { original, native, verify };
    Mode mode = Mode::original;
    Tuning tuning;

    static std::optional<Mode> parse_mode(const std::string& name) {
        if (name == "original") return Mode::original;
        if (name == "native") return Mode::native;
        if (name == "verify") return Mode::verify;
        return std::nullopt;
    }
    // Lines of `name = value`; # starts a comment. Returns an error message or "".
    std::string load(const std::string& path) {
        std::ifstream file(path);
        if (!file) return "cannot open battle rules file";
        struct Setting { const char* name; unsigned& value; long low, high; } settings[] = {
            {"party_damage_percent", tuning.battle.party_damage_percent, 0, 10000},
            {"enemy_damage_percent", tuning.battle.enemy_damage_percent, 0, 10000},
            {"critical_start", tuning.battle.critical_start, 0, 255},
            {"hit_bonus", tuning.battle.hit_bonus, 0, 1000},
            {"hit_roll", tuning.battle.hit_roll, 1, 255},
            {"party_action_points_percent", tuning.turns.party_action_points_percent, 1, 1000},
            {"enemy_action_points_percent", tuning.turns.enemy_action_points_percent, 1, 1000},
            {"party_initiative_bonus", tuning.turns.party_initiative_bonus, 0, 255},
            {"party_magic_damage_percent", tuning.actions.party_magic_damage_percent, 0, 10000},
            {"enemy_magic_damage_percent", tuning.actions.enemy_magic_damage_percent, 0, 10000},
            {"escape_bonus", tuning.actions.escape_bonus, 0, 25},
            {"fix_confuse_spell", tuning.actions.fix_confuse_spell, 0, 1},
            {"fix_bow_beam", tuning.actions.fix_bow_beam, 0, 1},
        };
        std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            line = line.substr(0, line.find('#'));
            std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string name, extra; long value = 0;
            if (!(text >> name)) continue;
            const auto setting = std::find_if(std::begin(settings), std::end(settings), [&](const auto& s) { return name == s.name; });
            if (setting == std::end(settings) || !(text >> value) || value < setting->low || value > setting->high || (text >> extra))
                return "battle rules file: problem on line " + std::to_string(number);
            setting->value = unsigned(value);
        }
        return {};
    }

    void before_instruction(pce::Bus& bus, pce::Cpu& cpu) {
        if (mode == Mode::original) return;
        while (!pending_.empty() && cpu.pc == pending_.back().return_pc && cpu.sp == pending_.back().return_sp) finish_check(bus, cpu);
        if (mode == Mode::verify) turns_.verify(bus, cpu);
        if (cpu.pc < 0x6000 || cpu.pc >= 0x8000) return;
        if (mode == Mode::native && turns_.native(bus, cpu, tuning)) return;
        if (turns_.watching() && cpu.mpr[3] == 0x6B) return;      // covered by checking the whole turn
        for (std::size_t i = 0; i < rewritten_count; ++i)
            if (cpu.pc == rewritten[i].address && cpu.mpr[3] == rewritten[i].bank) { enter(i, bus, cpu); return; }
    }

    // A move the C++ rules are playing can't be saved halfway: the plan isn't in
    // the game's memory. Saving waits for it to finish.
    bool busy() const { return turns_.playing(); }
    // After loading a saved state.
    void reset() { turns_.reset(); pending_.clear(); }

    std::string report() const {
        std::ostringstream out; std::uint64_t total = 0;
        out << "battle rules:";
        for (std::size_t i = 0; i < rewritten_count; ++i) { out << ' ' << rewritten[i].name << ' ' << calls_[i] << ','; total += calls_[i]; }
        out << " total " << total << ", turns " << turns_.passes << " (" << turns_.mismatches << " differ, " << turns_.cues_played << " cues played), mismatches " << mismatches_ << ", unchecked " << pending_.size() + dropped_;
        if (std::getenv("ED_SOAK")) { out << "\nactions played:"; for (int i = 0; i < 256; ++i) if (turns_.actions_done[i]) out << ' ' << std::hex << i << 'x' << std::dec << turns_.actions_done[i]; }
        return out.str();
    }

private:
    struct Pending { std::size_t routine; std::uint16_t return_pc; std::uint8_t return_sp; Effects effects; };
    std::vector<Pending> pending_;
    std::uint64_t calls_[rewritten_count]{}, mismatches_ = 0, dropped_ = 0;

    TurnPlayer turns_;

    static std::span<const std::uint8_t> view(const pce::Bus& bus) { return {bus.bytes->data(), bus.bytes->size()}; }

    void enter(std::size_t index, pce::Bus& bus, pce::Cpu& cpu) {
        const auto game = view(bus); const auto& routine = rewritten[index];
        if (cpu.mpr[1] != 0xF8 || cpu.mpr[7] != 0x87 || !code_matches(routine, game)) return;
        auto effects = routine.run(game, {cpu.a, cpu.x, cpu.y}, mode == Mode::verify ? Tuning{} : tuning);
        if (!effects) return;
        ++calls_[index];
        if (mode == Mode::verify) {
            const auto stack = [&](unsigned sp) { return game[memory::work_ram | 0x100 | (sp & 0xFF)]; };
            if (pending_.size() >= 16) { pending_.erase(pending_.begin()); ++dropped_; }
            pending_.push_back({index, std::uint16_t((stack(cpu.sp + 1) | stack(cpu.sp + 2) << 8) + 1), std::uint8_t(cpu.sp + 2), *effects});
            return;
        }
        for (const auto& write : effects->writes) (*bus.bytes)[write.address] = write.value;
        if (effects->a) { cpu.a = *effects->a; cpu.nz(cpu.a); }
        if (effects->x) cpu.x = *effects->x;
        if (effects->y) cpu.y = *effects->y;
        if (effects->carry) cpu.p = std::uint8_t(*effects->carry ? cpu.p | pce::C : cpu.p & ~pce::C);
        cpu.p &= ~pce::T;
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
    }

    void finish_check(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto want = pending_.back(); pending_.pop_back();
        const auto game = view(bus); const auto& e = want.effects;
        const bool same = std::all_of(e.writes.begin(), e.writes.end(), [&](const auto& w) { return game[w.address] == w.value; }) &&
            (!e.carry || *e.carry == bool(cpu.p & pce::C)) && (!e.a || *e.a == cpu.a) && (!e.x || *e.x == cpu.x) && (!e.y || *e.y == cpu.y);
        if (!same) { ++mismatches_; std::fprintf(stderr, "battle rules differ: %s\n", rewritten[want.routine].name); }
    }
};

} // namespace ed
