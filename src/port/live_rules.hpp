// Runs the C++ battle rules inside the live game.
//   original: the game's own (recompiled) code decides everything
//   native:   the C++ rules replace it, with optional tuning
//   verify:   the game's code decides, and the C++ answer is checked against it
#pragma once
#include "battle_memory.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>

namespace ed {

class LiveRules {
public:
    enum class Mode { original, native, verify };
    Mode mode = Mode::original;
    BattleTuning tuning;
    std::uint64_t hit_checks = 0, hits = 0, mismatches = 0;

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
        std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            line = line.substr(0, line.find('#'));
            std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string name, extra; long value;
            if (!(text >> name)) continue;
            unsigned low = 0, high = 0, *slot = nullptr;
            if (name == "party_damage_percent") slot = &tuning.party_damage_percent, high = 10000;
            else if (name == "enemy_damage_percent") slot = &tuning.enemy_damage_percent, high = 10000;
            else if (name == "critical_start") slot = &tuning.critical_start, high = 255;
            else if (name == "hit_bonus") slot = &tuning.hit_bonus, high = 1000;
            else if (name == "hit_roll") slot = &tuning.hit_roll, low = 1, high = 255;
            if (!slot || !(text >> value) || value < long(low) || value > long(high) || (text >> extra))
                return "battle rules file: problem on line " + std::to_string(number);
            *slot = unsigned(value);
        }
        return {};
    }

    void before_instruction(pce::Bus& bus, pce::Cpu& cpu) {
        if (mode == Mode::original) return;
        if (pending_ && cpu.pc == pending_->return_pc && cpu.sp == pending_->return_sp) finish_check(bus, cpu);
        const bool check = cpu.pc == memory::hit_check, strike = cpu.pc == memory::physical_damage;
        if (!check && !strike) return;
        if (cpu.mpr[1] != 0xF8 || cpu.mpr[3] != 0x6B || cpu.mpr[7] != 0x87) return;
        memory::View game{{bus.bytes->data(), bus.bytes->size()}};
        const auto same = [&](const auto& code) {
            return std::equal(std::begin(code), std::end(code), game.ram.begin() + (memory::rules_bank | (cpu.pc & 0x1FFF)));
        };
        if (check ? !same(memory::hit_check_code) : !same(memory::physical_damage_code)) return;
        if (game.attacker() >= combatant_count || game.target() >= combatant_count) return;

        const auto attacker = game.read_attacker(); const auto defender = game.read_defender();
        auto random = game.read_random(); auto charge = game.critical_charge();
        const auto rules = mode == Mode::verify ? BattleTuning{} : tuning;
        bool connects = false; Hit hit;
        if (check) { connects = attack_hits(attacker, defender, random, rules); ++hit_checks; }
        else { hit = physical_hit(attacker, defender, charge, random, rules); ++hits; }

        if (mode == Mode::verify) {
            const std::uint16_t back = stack(game, cpu.sp + 1) | stack(game, cpu.sp + 2) << 8;
            pending_ = Pending{std::uint16_t(back + 1), std::uint8_t(cpu.sp + 2), check, connects, hit, random, charge};
            return;
        }
        game.write_random(random);
        if (check) {
            cpu.p = std::uint8_t(connects ? cpu.p | pce::C : cpu.p & ~pce::C);
            cpu.y = game.target();
        } else { game.write_hit(hit); game.critical_charge() = charge; }
        cpu.p &= ~pce::T;
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
    }

private:
    struct Pending { std::uint16_t return_pc; std::uint8_t return_sp; bool check, connects; Hit hit; Random random; std::uint8_t charge; };
    std::optional<Pending> pending_;

    static unsigned stack(const memory::View& game, unsigned sp) { return game.ram[memory::work_ram | 0x100 | (sp & 0xFF)]; }
    void finish_check(pce::Bus& bus, const pce::Cpu& cpu) {
        const auto want = *pending_; pending_.reset();
        memory::View game{{bus.bytes->data(), bus.bytes->size()}};
        const auto random = game.read_random();
        const bool same = random.low == want.random.low && random.high == want.random.high &&
            (want.check ? want.connects == bool(cpu.p & pce::C) : want.hit == game.read_hit() && want.charge == game.critical_charge());
        if (!same) {
            ++mismatches;
            std::fprintf(stderr, "battle rules differ: %s, C++ %u%s, game %u%s\n", want.check ? "hit check" : "damage",
                want.hit.damage, want.hit.critical ? " critical" : "", game.read_hit().damage, game.read_hit().critical ? " critical" : "");
        }
    }
};

} // namespace ed
