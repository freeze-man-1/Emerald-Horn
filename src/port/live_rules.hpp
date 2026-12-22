// Runs the C++ battle rules inside the live game.
//   original: the game's own (recompiled) code decides everything
//   native:   the C++ rules replace it, with optional tuning
//   verify:   the game's code decides, and the C++ answer is checked against it
#pragma once
#include "party_routines.hpp"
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
        if (!file) return "cannot open rules file";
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
            {"exp_percent", tuning.party.exp_percent, 0, 10000},
            {"gold_percent", tuning.party.gold_percent, 0, 10000},
            {"level_gain_bonus", tuning.party.level_gain_bonus, 0, 50},
            {"enemy_hp_percent", tuning.enemies.hp_percent, 1, 10000},
            {"enemy_attack_percent", tuning.enemies.attack_percent, 0, 10000},
            {"enemy_defense_percent", tuning.enemies.defense_percent, 0, 10000},
            {"most_enemies", tuning.enemies.most_enemies, 1, 8},
        };
        std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            line = line.substr(0, line.find('#'));
            std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string name, extra; long value = 0;
            if (!(text >> name)) continue;
            const auto setting = std::find_if(std::begin(settings), std::end(settings), [&](const auto& s) { return name == s.name; });
            if (setting == std::end(settings) || !(text >> value) || value < setting->low || value > setting->high || (text >> extra))
                return "rules file: problem on line " + std::to_string(number);
            setting->value = unsigned(value);
        }
        // An optional second file beside this one changes items, enemies and actions.
        const auto slash = path.find_last_of("/\\");
        const auto data = (slash == std::string::npos ? std::string() : path.substr(0, slash + 1)) + "game-data.txt";
        if (std::ifstream(data)) return load_data(data);
        return {};
    }

    // Lines like `enemy 0x70 hp=200 exp=5`, for items, enemies and battle actions.
    std::string load_data(const std::string& path) {
        std::ifstream file(path);
        if (!file) return "cannot open game data file";
        using D = DataChange;
        struct Name { const char* name; D::Field field; long low, high; };
        static constexpr Name item_fields[] = {{"price", D::price, 0, 65535}, {"attack", D::attack, 0, 999}, {"defense", D::defense, 0, 999}, {"intelligence", D::intelligence, -128, 127},
            {"agility", D::agility, -128, 127}, {"action_points", D::action_points, -128, 127}, {"attack_cost", D::attack_cost, 1, 255}, {"range", D::range, 1, 20}};
        static constexpr Name enemy_fields[] = {{"hp", D::hp, 1, 65535}, {"attack", D::attack, 0, 65535}, {"defense", D::defense, 0, 65535}, {"intelligence", D::intelligence, 0, 255},
            {"agility", D::agility, 0, 255}, {"action_points", D::action_points, 0, 255}, {"exp", D::exp, 0, 65535}, {"gold", D::gold, 0, 65535}, {"habits", D::habits, 0, 63}};
        static constexpr Name action_fields[] = {{"cost", D::cost, 0, 255}, {"amount", D::amount, 0, 65535}};
        std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            const auto wrong = [&] { return "game data file: problem on line " + std::to_string(number); };
            line = line.substr(0, line.find('#'));
            std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string kind, word, name;
            if (!(text >> kind)) continue;
            std::span<const Name> names; D change{};
            if (kind == "item") { change.kind = D::item; names = item_fields; }
            else if (kind == "enemy") { change.kind = D::enemy; names = enemy_fields; }
            else if (kind == "action") { change.kind = D::action; names = action_fields; }
            else return wrong();
            const auto parse = [&](long& out) { char* end = nullptr; if (!(text >> word)) return false; out = std::strtol(word.c_str(), &end, 0); return !*end; };
            long id = 0;
            if (!parse(id) || id < 1 || id > (change.kind == D::item ? item_count - 1 : change.kind == D::action ? action_count - 1 : 0x7E)) {
                if (!(change.kind == D::enemy && id > 0x7F && id < 256)) return wrong();
            }
            change.number = int(id);
            while (text >> name) {
                const auto field = std::find_if(names.begin(), names.end(), [&](const auto& n) { return name == n.name; });
                if (field == names.end() || !parse(change.value) || change.value < field->low || change.value > field->high) return wrong();
                change.field = field->field;
                tuning.data.push_back(change);
            }
        }
        return {};
    }

    void before_instruction(pce::Bus& bus, pce::Cpu& cpu) {
        if (mode == Mode::original) return;
        while (!pending_.empty() && cpu.pc == pending_.back().return_pc && cpu.sp == pending_.back().return_sp) finish_check(bus, cpu);
        if (mode == Mode::verify) turns_.verify(bus, cpu);
        if (mode == Mode::native && turns_.native(bus, cpu, tuning)) return;
        const auto& here = lookup()[cpu.pc & 0x3FFF];            // $4000-$7fff
        if (!here || (cpu.pc >> 14) != 1) return;
        if (turns_.watching() && cpu.mpr[3] == 0x6B && cpu.pc >= 0x6F00 && cpu.pc < 0x7090) return;      // covered by checking the whole turn
        for (std::size_t i = here - 1; i < routine_count && routine(i).address == cpu.pc; ++i)
            if (cpu.mpr[cpu.pc >> 13] == routine(i).bank) { enter(i, bus, cpu); return; }
    }

    // A move the C++ rules are playing can't be saved halfway: the plan isn't in
    // the game's memory. Saving waits for it to finish.
    bool busy() const { return turns_.playing(); }
    // After loading a saved state.
    void reset() { turns_.reset(); pending_.clear(); }

    std::string report() const {
        std::ostringstream out; std::uint64_t total = 0;
        out << "rules:";
        for (std::size_t i = 0; i < routine_count; ++i) if (calls_[i]) { out << ' ' << routine(i).name << ' ' << calls_[i] << ','; total += calls_[i]; }
        out << " total " << total << ", turns " << turns_.passes << " (" << turns_.mismatches << " differ, " << turns_.cues_played << " cues played), mismatches " << mismatches_ << ", unchecked " << pending_.size() + dropped_;
        if (std::getenv("ED_SOAK")) { out << "\nactions played:"; for (int i = 0; i < 256; ++i) if (turns_.actions_done[i]) out << ' ' << std::hex << i << 'x' << std::dec << turns_.actions_done[i]; }
        return out.str();
    }

private:
    struct Pending { std::size_t routine; std::uint16_t return_pc; std::uint8_t return_sp; Effects effects; };
    std::vector<Pending> pending_;
    static constexpr std::size_t routine_count = std::size(rewritten) + std::size(party_table);
    std::uint64_t calls_[routine_count]{}, mismatches_ = 0, dropped_ = 0;

    // Every rewritten routine, ordered by address so that those sharing one are together.
    static const Routine& routine(std::size_t i) {
        static const auto all = [] {
            std::array<Routine, routine_count> r{};
            std::copy(std::begin(party_table), std::end(party_table), std::copy(std::begin(rewritten), std::end(rewritten), r.begin()));
            std::stable_sort(r.begin(), r.end(), [](const auto& a, const auto& b) { return a.address < b.address; });
            return r;
        }();
        return all[i];
    }
    static const std::vector<std::uint8_t>& lookup() {           // address -> first routine there, plus one
        static const auto table = [] {
            std::vector<std::uint8_t> t(0x4000);
            for (std::size_t i = routine_count; i-- > 0;) t[routine(i).address & 0x3FFF] = std::uint8_t(i + 1);
            return t;
        }();
        return table;
    }

    TurnPlayer turns_;

    static std::span<const std::uint8_t> view(const pce::Bus& bus) { return {bus.bytes->data(), bus.bytes->size()}; }

    void enter(std::size_t index, pce::Bus& bus, pce::Cpu& cpu) {
        const auto game = view(bus); const auto& routine = LiveRules::routine(index);
        if (cpu.mpr[1] != 0xF8 || cpu.mpr[7] != 0x87 || !code_matches(routine, game)) return;
        auto effects = routine.run(game, {cpu.a, cpu.x, cpu.y}, mode == Mode::verify ? Tuning{} : tuning);
        if (!effects) return;
        ++calls_[index];
        if (mode == Mode::verify) {
            const auto stack = [&](unsigned sp) { return game[memory::work_ram | 0x100 | (sp & 0xFF)]; };
            if (pending_.size() >= 16) { pending_.erase(pending_.begin()); ++dropped_; }
            pending_.push_back({index, routine.exit ? routine.exit : std::uint16_t((stack(cpu.sp + 1) | stack(cpu.sp + 2) << 8) + 1), std::uint8_t(routine.exit ? cpu.sp : cpu.sp + 2), *effects});
            return;
        }
        for (const auto& write : effects->writes) (*bus.bytes)[write.address] = write.value;
        if (effects->a) { cpu.a = *effects->a; cpu.nz(cpu.a); }
        if (effects->x) cpu.x = *effects->x;
        if (effects->y) cpu.y = *effects->y;
        if (effects->zero) cpu.p = std::uint8_t(*effects->zero ? cpu.p | pce::Z : cpu.p & ~pce::Z);
        if (effects->carry) cpu.p = std::uint8_t(*effects->carry ? cpu.p | pce::C : cpu.p & ~pce::C);
        cpu.p &= ~pce::T;
        if (routine.exit) { cpu.pc = routine.exit; return; }
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
    }

    void finish_check(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto want = pending_.back(); pending_.pop_back();
        const auto game = view(bus); const auto& e = want.effects;
        // Later writes to the same place count.
        const auto wrong = std::find_if(e.writes.begin(), e.writes.end(), [&](const auto& w) {
            return game[w.address] != w.value && std::none_of(&w + 1, e.writes.data() + e.writes.size(), [&](const auto& later) { return later.address == w.address; }); });
        const bool same = wrong == e.writes.end() &&
            (!e.carry || *e.carry == bool(cpu.p & pce::C)) && (!e.zero || *e.zero == bool(cpu.p & pce::Z)) && (!e.a || *e.a == cpu.a) && (!e.x || *e.x == cpu.x) && (!e.y || *e.y == cpu.y);
        if (same) return;
        ++mismatches_;
        if (wrong == e.writes.end()) std::fprintf(stderr, "rules differ: %s (result)\n", routine(want.routine).name);
        else std::fprintf(stderr, "rules differ: %s (%02X:%04X is %02X, C++ says %02X)\n", routine(want.routine).name, unsigned(wrong->address >> 13), unsigned(wrong->address & 0x1FFF), game[wrong->address], wrong->value);
    }
};

} // namespace ed
