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
#include "original_cues.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace ed {

class TurnPlayer {
public:
    std::uint64_t passes = 0, mismatches = 0, cues_played = 0;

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
        before_ = memory::read(ram(bus));
        if (pass->kind == Kind::item) before_.item = cpu.a;
        if (!playable(before_, pass->kind)) return;
        watched_ = pass; watching_ = true; task_ = task; hook_sp_ = cpu.sp;
        return_pc_ = pass->kind == Kind::attack ? return_address(bus, cpu) : 0;
        seen_.clear(); rolls_.clear(); cue_end_ = 0;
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
    struct Ending { std::uint16_t pc = 0; bool carry = false; };
    struct Shot { Event event; BattleState state; };         // a cue and the battle at that moment

    struct Scribe : Stage {
        const BattleState& state; std::vector<Shot>& script;
        Scribe(const BattleState& state, std::vector<Shot>& script) : state(state), script(script) {}
        void cue(Cue c, int value, int who) override { script.push_back({{c, value, who}, state}); }
    };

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
        case Kind::enemy: return {std::uint16_t(engine.enemy_pass() == Next::turn_over ? 0x640B : 0x669D)};
        case Kind::party: { const auto next = engine.party_pass();
            return {std::uint16_t(next == Next::manual ? 0x6439 : next == Next::turn_over ? 0x640B : 0x64CB)}; }
        case Kind::item: { const bool used = engine.use_item(); return {std::uint16_t(used ? 0x6B38 : 0x6B1D), !used}; }
        case Kind::escape: engine.try_escape(); return {0x6A43};
        case Kind::attack: engine.attack_target(); return {};
        }
        return {};
    }

    // ---------------------------------------------------------------- native

    bool begin(pce::Bus& bus, pce::Cpu& cpu, const Tuning& tuning) {
        const auto* pass = pass_at(bus, cpu);
        if (!pass) return false;
        auto state = memory::read(ram(bus));
        if (pass->kind == Kind::item) state.item = cpu.a;
        if (!playable(state, pass->kind)) return false;
        script_.clear(); next_ = 0; new_arrival_ = -1;
        Scribe scribe{state, script_};
        BattleEngine engine(state, scribe, tuning);
        ending_ = decide(engine, *pass, state);
        final_ = state;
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
            cpu.a = std::uint8_t(value); cpu.x = 0; cpu.y = std::uint8_t(who);
            const auto react = [&] { return memory[memory::stats(0xEB4A + who)]; };
            switch (cue) {
            case Cue::message: return call(0x6CD7);
            case Cue::speech:                                  // comes with its line
                if (next_ >= script_.size()) continue;
                cpu.a = std::uint8_t(script_[next_++].event.value);
                return call(0x6608);
            case Cue::sound: return call(0x4ACD);
            case Cue::wait: if (work(0x2228) & 1) continue; return call(0x7E66);   // holding the button hurries things along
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
        if (cpu.pc == 0xE0BA && cpu.mpr[7] == 0) rolls_.push_back({game[memory::random_low], game[memory::random_high], game[memory::random_entropy]});
        // An attack ends when it returns to its caller.
        if (watched_->kind == Kind::attack && cpu.pc == return_pc_ && cpu.sp == std::uint8_t(hook_sp_ + 2)) return finish_watching(bus, cpu);
        if (cpu.mpr[3] == 0x6F && cpu.pc == 0x6890) { seen_.push_back({Cue::step, cpu.a, game[memory::work(0x3225)]}); return; }
        if (cue_end_) {                                        // what a cue's own routine does isn't our business
            if (cpu.pc != cue_end_ || cpu.sp != cue_end_sp_) return;
            cue_end_ = 0;
        }
        if (const auto event = original_cue(game, cpu.pc, cpu.mpr[3], cpu.a, cpu.x, cpu.y)) {
            seen_.push_back(*event);
            if (event->cue != Cue::remove && event->cue != Cue::tremble) { cue_end_ = return_address(bus, cpu); cue_end_sp_ = std::uint8_t(cpu.sp + 2); }
        }
    }

    void finish_watching(const pce::Bus& bus, const pce::Cpu& cpu) {
        watching_ = false; ++passes;
        auto state = before_; RandomTape tape{rolls_.data(), rolls_.size()}; state.random.tape = &tape;
        script_.clear(); Scribe scribe{state, script_}; BattleEngine engine(state, scribe);
        const auto ending = decide(engine, *watched_, state);
        std::string problem;
        if (ending.pc && ending.pc != cpu.pc && !(watched_->kind == Kind::item && (cpu.p & pce::C) && ending.carry)) problem = "ends differently";
        if (problem.empty() && tape.used != rolls_.size()) problem = "different number of random rolls";
        std::vector<Event> ours; new_arrival_ = -1;
        for (const auto& shot : script_) { ours.push_back(plain(shot.event)); if (shot.event.cue == Cue::create) new_arrival_ = shot.event.who; }
        if (new_arrival_ >= 0) {                               // the arrival's own effects aren't listed by the rules
            const auto at = std::find_if(ours.begin(), ours.end(), [](auto& e) { return e.cue == Cue::create; }) - ours.begin();
            ours.resize(at); if (seen_.size() > std::size_t(at)) seen_.resize(at);
        }
        for (auto& e : seen_) e = plain(e);
        if (problem.empty() && ours != seen_) problem = "different events";
        const auto game = ram(bus);
        if (problem.empty()) put_state(state, [&](std::uint32_t at, std::uint8_t value) {
            if (game[at] == value || !problem.empty() || at == memory::random_low || at == memory::random_high) return;
            char text[60]; std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", unsigned(at >> 13), unsigned(at & 0x1FFF), game[at], value); problem = text; });
        script_.clear();
        if (problem.empty()) return;
        ++mismatches;
        std::fprintf(stderr, "battle turn differs (pass %d, actor %d, %zu rolls, %zu events): %s\n", int(watched_->kind), before_.actor, rolls_.size(), seen_.size(), problem.c_str());
        const auto list = [](const char* side, const auto& events) { std::fprintf(stderr, "  %s:", side); for (const auto& e : events) std::fprintf(stderr, " %d(%X,%d)", int(e.cue), unsigned(e.value), e.who); std::fputc('\n', stderr); };
        list("game", seen_); list("C++ ", ours);
    }

    bool playing_ = false, watching_ = false;
    std::vector<Shot> script_; std::size_t next_ = 0; BattleState final_; Ending ending_; int new_arrival_ = -1;
    std::uint16_t hook_ = 0; std::uint8_t hook_sp_ = 0;
    const Pass* watched_ = nullptr; BattleState before_; int task_ = 0; std::uint16_t return_pc_ = 0, cue_end_ = 0; std::uint8_t cue_end_sp_ = 0;
    std::vector<Event> seen_; std::vector<RandomTape::Seed> rolls_;
};

} // namespace ed
