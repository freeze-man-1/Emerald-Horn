// Plays battle turns decided by the C++ rules inside the live game.
//
// The original runs a turn as a series of passes, each a decision and its
// result. At the start of a pass, `native` mode lets the C++ rules work out the
// whole pass at once on a copy of the battle. The cues they give are then
// played one by one with the game's own message, animation and sound routines:
// before each, the battle's state at that moment is written to the game.
//
// `verify` mode lets the original run the pass, writes down everything it does,
// and then has the C++ rules replay it with the same random numbers.
#pragma once
#include "../rules/mod_hooks.hpp"
#include "dragon_show.hpp"
#include "original_cues.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace ed {

class TurnPlayer {
public:
    std::uint64_t passes = 0, mismatches = 0, cues_played = 0;
    int actions_done[256]{};                                  // for the developer test

    bool watching() const { return watching_; }
    bool playing() const { return playing_; }
    void reset() { playing_ = watching_ = false; script_.clear(); }

    // Returns true if it changed where the game continues.
    bool native(pce::Bus& bus, pce::Cpu& cpu, const Tuning& tuning) {
        if (playing_) {
            if (cpu.pc != hook_ || cpu.sp != hook_sp_ || cpu.mpr[3] != 0x6F) return false;
            play_next(bus, cpu);
        } else if (!begin(bus, cpu, tuning)) return false;
        // A pass often leads straight into the next one.
        while (!playing_ && begin(bus, cpu, tuning)) {}
        return true;
    }

    void verify(pce::Bus& bus, const pce::Cpu& cpu) {
        const int task = bus.bytes->data()[memory::work(0x202C)];
        if (watching_ && task == task_) {
            if (cpu.sp == hook_sp_ && is_ending(cpu)) finish_watching(bus, cpu);
            else observe(bus, cpu);
        }
        if (watching_) return;
        const auto* pass = pass_at(bus, cpu);
        if (!pass) return;
        soak(bus, *pass);
        before_ = memory::read(ram(bus));
        if (pass->kind == Kind::item) before_.item = cpu.a;
        if (!playable(before_, pass->kind)) return;
        watched_ = pass; watching_ = true; task_ = task; hook_sp_ = cpu.sp;
        return_pc_ = pass->kind == Kind::attack ? return_address(bus, cpu) : 0;
        seen_.clear(); rolls_.clear(); cue_end_ = roll_end_ = 0; hurried_ = resumed_ = false;
    }

private:
    enum class Kind { start, party, enemy, attack, item, escape };
    struct Pass { Kind kind; std::uint16_t address; std::uint8_t code[8]; };
    static constexpr Pass passes_[] = {
        {Kind::start,  0x63A5, {0xA6,0xAE,0xE0,0x05,0xB0,0x1A,0xB3,0x04}},
        {Kind::party,  0x64E1, {0x20,0x7B,0x66,0xA6,0xAE,0xB3,0x08,0x5C}},
        {Kind::enemy,  0x669D, {0xAD,0xB1,0x35,0xC9,0x0F,0xD0,0x0F,0xEE}},   // the 0F is a variable
        {Kind::attack, 0x71BB, {0xA2,0x47,0xA4,0xAE,0xB9,0xD1,0xE9,0xD0}},
        {Kind::item,   0x6B0A, {0xDD,0xD4,0x6B,0xF0,0x15,0x22,0x18,0x69}},
        {Kind::escape, 0x6B9C, {0xAD,0xA8,0x35,0x0A,0x0A,0x18,0x69,0x0C}},
    };
    // Where the game goes on after a pass. 0 = return to the caller.
    struct Ending { std::uint16_t pc = 0; bool carry = false, arrival = false; };
    struct Shot { Event event; BattleState state; };         // a cue and the battle at that moment

    struct Scribe : Stage {
        const BattleState& state; std::vector<Shot>& script;
        Scribe(const BattleState& state, std::vector<Shot>& script) : state(state), script(script) {}
        void cue(Cue c, int value, int who) override { script.push_back({{c, value, who}, state}); }
    };

    // Developer test (environment variable ED_SOAK=seed): everyone fights on their
    // own with random actions and plenty of HP, so every action gets played.
    void soak(pce::Bus& bus, const Pass& pass) {
        static const char* seed = std::getenv("ED_SOAK");
        if (!seed || (pass.kind != Kind::party && pass.kind != Kind::enemy)) return;
        static std::mt19937 g{unsigned(std::atoi(seed))};
        auto* memory = bus.bytes->data(); const int who = memory[memory::attacker];
        if (who >= combatant_count) return;
        memory[memory::work(0x35B7)] = 1;
        for (int i = 0; i < 4; ++i) memory[memory::stats(0xE8C0 + i * combatant_count + who)] = std::uint8_t(is_party(who) ? 2 + g() % 0x15 : 0x1F + g() % 26);
        for (int w = 0; w < combatant_count; ++w) if (!(memory[memory::stats(0xE95C + w)] & status::defeated)) {
            const int hp = g() % 8 ? 0x0D : 0;                 // now and then someone is nearly gone
            memory[memory::stats(0xEAC8 + w)] = 0x0F; if (memory[memory::stats(0xE88C + w)] < 2) memory[memory::stats(0xE88C + w)] = std::uint8_t(hp);
        }
    }

    static std::span<const std::uint8_t> ram(const pce::Bus& bus) { return {bus.bytes->data(), bus.bytes->size()}; }
    static std::uint16_t return_address(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto stack = [&](unsigned sp) { return bus.bytes->data()[memory::work_ram | 0x100 | (sp & 0xFF)]; };
        return std::uint16_t((stack(cpu.sp + 1) | stack(cpu.sp + 2) << 8) + 1);
    }

    static const Pass* pass_at(const pce::Bus& bus, const pce::Cpu& cpu) {
        if (cpu.mpr[3] != 0x6F || cpu.mpr[1] != 0xF8 || cpu.mpr[7] != 0x87) return nullptr;
        for (const auto& pass : passes_) {
            if (cpu.pc != pass.address || (pass.kind == Kind::item && cpu.x != 0)) continue;
            const auto* code = bus.bytes->data() + memory::in_code(0x6F, pass.address);
            for (int i = 0; i < 8; ++i) if (code[i] != pass.code[i] && !(pass.kind == Kind::enemy && i == 4)) return nullptr;
            return &pass;
        }
        return nullptr;
    }

    // While the item menu is open the game parks the actor at $80.
    static bool playable(const BattleState& s, Kind kind) {
        if (kind == Kind::item) return s.item_user < party_slots;
        return s.actor < combatant_count;
    }

    static Ending decide(BattleEngine& engine, const Pass& pass, const BattleState& s) {
        switch (pass.kind) {
        case Kind::start: return {std::uint16_t(engine.begin_turn() == Next::turn_over ? 0x640B : is_party(s.actor) ? 0x64CB : 0x669D)};
        case Kind::enemy: { const auto next = engine.enemy_pass();
            return {std::uint16_t(next == Next::turn_over ? 0x640B : 0x669D), false, next == Next::arrival}; }
        case Kind::party: { const auto next = engine.party_pass();
            return {std::uint16_t(next == Next::manual ? 0x6439 : next == Next::turn_over ? 0x640B : 0x64CB)}; }
        case Kind::item: { const bool used = engine.use_item(); if (used) mod_hooks::used(s.item, s.item_user); return {std::uint16_t(used ? 0x6B38 : 0x6B1D), !used}; }
        case Kind::escape: engine.try_escape(); return {0x6A43};
        case Kind::attack: engine.attack_target(); return {};
        }
        return {};
    }

    // ---------------------------------------------------------------- native

    bool begin(pce::Bus& bus, pce::Cpu& cpu, const Tuning& tuning) {
        const auto* pass = pass_at(bus, cpu);
        if (!pass) return false;
        soak(bus, *pass);
        auto state = memory::read(ram(bus));
        if (pass->kind == Kind::start) memory::decides_alone = -1;
        memory::allies_are_yours = tuning.turns.control_allies; state.you_decide = tuning.turns.control_allies && memory::decides_alone != state.actor && !memory::on_auto(state.actor_type); state.auto_battle |= memory::on_auto(atrushan); memory::changes = &tuning.data;
        const int ordered = std::exchange(memory::ordered, 0);
        if (pass->kind == Kind::party && state.actor_type == atrushan && ordered >= dragon::first_order) state.ordered = std::uint8_t(ordered);
        if (pass->kind == Kind::party && state.you_decide && state.actor_type != atrushan) { state.ordered = std::uint8_t(ordered); state.ordered_target = std::uint8_t(memory::ordered_target); }
        if (pass->kind == Kind::item) state.item = cpu.a;
        if (!playable(state, pass->kind)) return false;
        script_.clear(); next_ = 0; new_arrival_ = -1;
        Scribe scribe{state, script_};
        BattleEngine engine(state, scribe, tuning);
        ending_ = decide(engine, *pass, state); tuning_ = tuning;
        final_ = state;
        if (!script_.empty() && script_[0].event.cue != Cue::step) ++actions_done[script_[0].state.action];
        playing_ = true; hook_ = cpu.pc; hook_sp_ = cpu.sp; ++passes;
        play_next(bus, cpu);
        return true;
    }

    // Someone who arrived during the pass got their numbers from the disc: leave them.
    template <class Put> void put_state(const BattleState& state, Put put) const {
        memory::write(state, [&](std::uint32_t at, std::uint8_t value) { if (!of_new_arrival(at)) put(at, value); });
    }
    bool of_new_arrival(std::uint32_t at) const {
        if (new_arrival_ < 0 || at < memory::stats(0xE80A) || at > memory::stats(0xEB15)) return false;
        const auto address = 0xE000 | (at & 0x1FFF);
        if (address >= 0xEA05 && address < 0xEA05 + combatant_count * bag_size) return int(address - 0xEA05) / bag_size == new_arrival_;
        // All other tables hold 13 bytes each, back to back.
        const auto first = address >= 0xEA87 ? 0xEA87u : 0xE80Au;
        return int((address - first) % combatant_count) == new_arrival_;
    }

    void play_next(pce::Bus& bus, pce::Cpu& cpu) {
        auto* memory = bus.bytes->data();
        const auto put = [&](std::uint32_t at, std::uint8_t value) { memory[at] = value; };
        const auto work = [&](int address) -> std::uint8_t& { return memory[memory::work(address)]; };
        const auto code = [&](int address) -> std::uint8_t& { return memory[memory::in_code(0x6F, address)]; };
        const auto call = [&](int address) {
            const auto back = std::uint16_t(hook_ - 1);
            pce::push(bus, cpu, std::uint8_t(back >> 8)); pce::push(bus, cpu, std::uint8_t(back));
            cpu.pc = std::uint16_t(address); cpu.p &= ~(pce::T | pce::D); ++cues_played;
        };
        while (next_ < script_.size()) {
            const auto& shot = script_[next_++]; const auto [cue, value, who] = shot.event;
            put_state(shot.state, put);
            // Holding the button hurries repeated shots along: no pauses, one sound.
            const bool hurry = !language::is_japanese() && work(0x2228) & 1;
            if (cue == Cue::wait && hurry) continue;
            if (hurry && (cue == Cue::sound || (cue == Cue::projectile && value == 0x24)) && next_ >= 4 && script_[next_ - 4].event == shot.event) continue;
            cpu.a = std::uint8_t(value); cpu.x = 0; cpu.y = std::uint8_t(who);
            const auto react = [&] { return memory[memory::stats(0xEB4A + who)]; };
            switch (cue) {
            case Cue::message: return call(0x6CD7);
            case Cue::speech:                                  // comes with its line
                if (next_ >= script_.size()) continue;
                cpu.a = std::uint8_t(script_[next_++].event.value);
                return call(0x6608);
            case Cue::sound: return call(0x4ACD);
            case Cue::wait: return call(0x7E66);
            case Cue::wait_for_reader: return call(0x6CDF);
            case Cue::name_action: return call(0x6EA5);
            case Cue::name_item: return call(0x6EC0);
            case Cue::actor_glows: return call(0x7EFB);
            case Cue::projectile: return call(0x7F02);
            case Cue::target_glows: return call(0x7F09);
            case Cue::finish_effects: return call(0x7F10);
            case Cue::refresh_panel: cpu.x = std::uint8_t(who); return call(0x7E3A);
            case Cue::show_number: return call(0x7E53);
            case Cue::flash:
                if ((value & 15) == reaction::knocked_back) { work(0x2940 + react()) = std::uint8_t(value >> 4); cpu.a = reaction::knocked_back; }
                return call(0x7F62);
            case Cue::shake: code(0x7F42) = std::uint8_t(value >> 4); code(0x7F47) = std::uint8_t(value & 15); return call(0x7F3D);
            case Cue::tremble: return call(0x7C23);
            case Cue::dragon_comes: case Cue::dragon_goes: {   // our own pictures (dragon_show.hpp); the game waits meanwhile, one picture at a time
                auto& show = dragon::show;
                if (!show.running()) {
                    if (cue == Cue::dragon_goes) show.end();
                    else { show.begin(value, who); for (auto i = next_; i < script_.size() && script_[i].event.cue != Cue::dragon_rests; ++i) show.add(script_[i].event); }
                }
                const auto now = show.next(); if (now.what == dragon::Show::over) continue;
                --next_; if (now.what == dragon::Show::sound) { cpu.a = std::uint8_t(now.value); return call(0x4ACD); }
                if (now.what == dragon::Show::hurts) { cpu.a = reaction::hurt; cpu.y = memory[memory::target] = std::uint8_t(now.value); return call(0x7F62); }
                cpu.a = 1; return call(0x7E66);
            }
            case Cue::dragon_strikes: case Cue::dragon_breathes: case Cue::dragon_rests: continue;
            case Cue::remove: return call(0x7DB1);
            case Cue::step: {                                  // a whole walk at once; the last step comes first
                const auto first = next_ - 1;
                while (next_ < script_.size() && next_ - first < 64 && script_[next_].event.cue == Cue::step && script_[next_].event.who == who) ++next_;
                const auto steps = next_ - first;
                for (std::size_t i = 0; i < steps; ++i) work(0x35BE + int(i)) = std::uint8_t(script_[next_ - 1 - i].event.value);
                work(0x35BD) = std::uint8_t(steps);
                if (steps > 0 && who == shot.state.actor) return call(0x6852);
                return call(0x6854);
            }
            case Cue::create: {
                const auto& me = shot.state.field.combatants[shot.state.actor]; const auto& arrival = shot.state.field.combatants[who];
                const bool summon = value == 0x11;
                work(0x3225) = std::uint8_t(who); memory[memory::target] = std::uint8_t(summon ? shot.state.target : who);
                work(0x3231) = std::uint8_t(summon ? me.x : me.x + ((me.width - arrival.width) >> 1));
                work(0x3233) = std::uint8_t(summon ? me.y - 2 : me.y + me.height);
                if (!summon) work(0x322F) = value == 0x2C ? shot.state.actor_type : arrival.type;
                new_arrival_ = who;
                return call(summon ? 0x765F : 0x7C74);
            }
            }
        }
        put_state(final_, put);
        if (ending_.arrival) {                                 // now that the newcomer is there, go on
            auto state = memory::read(ram(bus)); script_.clear(); next_ = 0; new_arrival_ = -1;
            Scribe scribe{state, script_}; BattleEngine engine(state, scribe, tuning_);
            engine.finish_enemy_pass(); ending_.arrival = false; final_ = state;
            return play_next(bus, cpu);
        }
        playing_ = false; script_.clear();
        cpu.p = std::uint8_t(ending_.carry ? cpu.p | pce::C : cpu.p & ~pce::C); cpu.p &= ~pce::T;
        if (ending_.pc) { cpu.pc = ending_.pc; return; }
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
    }

    // ---------------------------------------------------------------- verify

    bool is_ending(const pce::Cpu& cpu) const {
        if (watched_->kind == Kind::attack) return false;
        if (cpu.mpr[3] != 0x6F) return false;
        switch (cpu.pc) {
        case 0x640B: case 0x64CB: case 0x6439: return watched_->kind == Kind::start || watched_->kind == Kind::party || watched_->kind == Kind::enemy;
        case 0x669D: return watched_->kind == Kind::start || watched_->kind == Kind::enemy;
        case 0x6B38: case 0x6B1D: return watched_->kind == Kind::item;
        case 0x6A43: return watched_->kind == Kind::escape;
        }
        return false;
    }

    void observe(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto game = ram(bus);
        hurried_ |= game[memory::work(0x2228)] & 1;
        // The System Card's random number routine returns the roll in A.
        if (roll_end_ && cpu.pc == roll_end_ && cpu.sp == roll_end_sp_) { rolls_.push_back(cpu.a); roll_end_ = 0; }
        if (cpu.pc == 0xE0BA && cpu.mpr[7] == 0) { roll_end_ = return_address(bus, cpu); roll_end_sp_ = std::uint8_t(cpu.sp + 2); }
        // An attack ends when it returns to its caller.
        if (watched_->kind == Kind::attack && cpu.pc == return_pc_ && cpu.sp == std::uint8_t(hook_sp_ + 2)) return finish_watching(bus, cpu);
        if (cpu.mpr[3] == 0x6F && cpu.pc == 0x6890) { seen_.push_back({Cue::step, cpu.a, game[memory::work(0x3225)]}); return; }
        if (cue_end_) {                                        // what a cue's own routine does isn't our business
            if (cpu.pc != cue_end_ || cpu.sp != cue_end_sp_) return;
            cue_end_ = 0;
            if (watched_->kind == Kind::enemy && !resumed_ && seen_.back().cue == Cue::create) {
                // Check the turn so far, then the rest with the newcomer in place.
                const auto pass = watched_; const int task = task_;
                if (compare(bus, cpu, true)) {
                    before_ = memory::read(ram(bus)); watched_ = pass; task_ = task; resumed_ = watching_ = true;
                    seen_.clear(); rolls_.clear();
                }
                return;
            }
        }
        if (const auto event = original_cue(game, cpu.pc, cpu.mpr[3], cpu.a, cpu.x, cpu.y)) {
            seen_.push_back(*event);
            if (event->cue != Cue::remove && event->cue != Cue::tremble) { cue_end_ = return_address(bus, cpu); cue_end_sp_ = std::uint8_t(cpu.sp + 2); }
        }
    }

    void finish_watching(const pce::Bus& bus, const pce::Cpu& cpu) { watching_ = false; ++passes; compare(bus, cpu, false); }

    // Returns whether the pass is only half over.
    bool compare(const pce::Bus& bus, const pce::Cpu& cpu, bool halfway) {
        auto state = before_; RandomTape tape{rolls_.data(), rolls_.size()}; state.random.tape = &tape;
        script_.clear(); Scribe scribe{state, script_}; BattleEngine engine(state, scribe);
        const auto ending = resumed_ ? (engine.finish_enemy_pass(), Ending{0x669D}) : decide(engine, *watched_, state);
        if (halfway && !ending.arrival) return false;          // a caster: nothing more to come but the ending
        std::vector<Event> ours; new_arrival_ = -1;
        for (const auto& shot : script_) { ours.push_back(plain(shot.event)); if (shot.event.cue == Cue::create) new_arrival_ = shot.event.who; }
        std::string problem;
        if (!halfway && ending.pc && ending.pc != cpu.pc && !(watched_->kind == Kind::item && (cpu.p & pce::C) && ending.carry)) problem = "ends differently";
        if (problem.empty() && new_arrival_ < 0 && tape.used != rolls_.size()) problem = "different number of random rolls";
        if (new_arrival_ >= 0) {                               // the arrival's own effects aren't listed by the rules
            const auto at = std::find_if(ours.begin(), ours.end(), [](auto& e) { return e.cue == Cue::create; }) - ours.begin();
            ours.resize(at); if (seen_.size() > std::size_t(at)) seen_.resize(at);
        }
        for (auto& e : seen_) e = plain(e);
        if (problem.empty() && !hurried_ && ours != seen_) problem = "different events";
        const auto game = ram(bus);
        if (problem.empty()) put_state(state, [&](std::uint32_t at, std::uint8_t value) {
            // Every flying effect marks who it touches, but only beams use that, and they start afresh.
            if (at >= memory::stats(0xE94F) && at < memory::stats(0xE94F) + combatant_count && !((game[at] ^ value) & ~marks::touched_by_beam)) return;
            if (game[at] == value || !problem.empty() || at == memory::random_low || at == memory::random_high) return;
            char text[60]; std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", unsigned(at >> 13), unsigned(at & 0x1FFF), game[at], value); problem = text; });
        if (!script_.empty() && script_[0].event.cue != Cue::step) ++actions_done[script_[0].state.action];
        script_.clear();
        if (problem.empty()) return true;
        ++mismatches;
        std::fprintf(stderr, "battle turn differs (pass %d, actor %d, %zu rolls, %zu events): %s\n", int(watched_->kind), before_.actor, rolls_.size(), seen_.size(), problem.c_str());
        std::fprintf(stderr, "  action %02X, arrival %d, fighter at %d,%d now %d,%d\n", state.action, new_arrival_, before_.field.combatants[before_.actor % combatant_count].x, before_.field.combatants[before_.actor % combatant_count].y,
            game[memory::stats(0xE817 + before_.actor % combatant_count)], game[memory::stats(0xE824 + before_.actor % combatant_count)]);
        if (std::getenv("ED_SOAK")) {
            std::fprintf(stderr, "  best cell %d,%d points %d->%d", before_.best_cell.x, before_.best_cell.y, before_.points, state.points);
            for (int i = 0; i < combatant_count; ++i) { const auto& c = before_.field.combatants[i];
                if (c.present()) std::fprintf(stderr, "\n  [%d] type %02X at %d,%d %dx%d status %02X victim %d habits %02X actions %02X %02X %02X %02X", i, c.type, c.x, c.y, c.width, c.height, c.status, c.victim, c.habits, c.actions[0], c.actions[1], c.actions[2], c.actions[3]); }
            std::fputc('\n', stderr);
        }
        const auto list = [](const char* side, const auto& events) { std::fprintf(stderr, "  %s:", side); for (const auto& e : events) std::fprintf(stderr, " %d(%X,%d)", int(e.cue), unsigned(e.value), e.who); std::fputc('\n', stderr); };
        list("game", seen_); list("C++ ", ours);
        return true;
    }

    bool playing_ = false, watching_ = false;
    std::vector<Shot> script_; std::size_t next_ = 0; BattleState final_; Ending ending_; Tuning tuning_; int new_arrival_ = -1; bool hurried_ = false, resumed_ = false;
    std::uint16_t hook_ = 0; std::uint8_t hook_sp_ = 0;
    const Pass* watched_ = nullptr; BattleState before_; int task_ = 0; std::uint16_t return_pc_ = 0, cue_end_ = 0; std::uint8_t cue_end_sp_ = 0;
    std::vector<Event> seen_; std::vector<std::uint8_t> rolls_; std::uint16_t roll_end_ = 0; std::uint8_t roll_end_sp_ = 0;
};

} // namespace ed
