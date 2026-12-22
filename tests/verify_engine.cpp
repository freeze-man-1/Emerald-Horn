// Plays whole decisions with the ORIGINAL machine code and with the C++ engine
// from the same random battle, then compares every byte of the battle state and
// every message, sound, effect and step in order.
// The original's drawing routines are cut off at the door; everything else runs.
#include "../src/port/original_cues.hpp"
#include "pce/runtime.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
using namespace ed;

// Each event together with what the player could notice at that moment.
struct Moment { Event event; std::uint64_t scene; bool operator==(const Moment&) const = default; };
using Log = std::vector<Moment>;

// The action point of a step is spent as it starts; when exactly can't be seen.
std::uint64_t scene(const BattleState& s, Cue cue) {
    std::uint64_t h = 1469598103934665603ull; const auto mix = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    for (const auto& c : s.field.combatants) { mix(c.type); mix(c.hp); mix(c.max_hp); mix(c.status); mix(c.x); mix(c.y); mix(c.width << 8 | c.height); }
    mix(s.amount); if (cue != Cue::step) mix(s.points); mix(s.actor); mix(s.target);
    return h;
}
std::uint64_t scene(std::span<const std::uint8_t> ram, Cue cue) { return scene(memory::read(ram), cue); }
const char* cue_names[] = {"message","speech","sound","wait","wait_for_reader","name_action","name_item","actor_glows","projectile",
    "target_glows","finish_effects","refresh_panel","show_number","flash","shake","tremble","step","remove","create"};

struct Recorder : Stage {
    const BattleState& state; Log log;
    explicit Recorder(const BattleState& state) : state(state) {}
    void cue(Cue c, int value, int who) override { log.push_back({plain({c, value, who}), scene(state, c)}); }
};

struct Original {
    pce::Bus bus; std::vector<std::uint8_t> clean; Log log; bool gave_up = false, carry = false;
    std::pair<int, int> trail[24]; long last = 0;
    std::uint8_t* ram() { return bus.bytes->data(); }
    std::uint8_t& work(int a) { return ram()[memory::work(a)]; }
    explicit Original(const char* path) : clean(0x200000) {
        std::ifstream f(path, std::ios::binary);
        if (!f.read(reinterpret_cast<char*>(clean.data()), 0x200000)) { std::puts("cannot read snapshot"); std::exit(2); }
        for (int b = 0; b < 0x20; ++b) bus.kind[b] = pce::BankKind::rom;
        for (int b = 0x68; b < 0x88; ++b) bus.kind[b] = pce::BankKind::ram;
        bus.kind[0xF8] = pce::BankKind::ram;
        restore();
    }
    void restore() { std::copy(clean.begin(), clean.end(), ram()); work(0x2228) = 0; }
    pce::Cpu cpu(int bank, int pc, int stack = 0xF0) {
        pce::Cpu s; s.mpr = {0xFF,0xF8,0x68,std::uint8_t(bank),0x78,0x79,0x72,0x87};
        s.sp = std::uint8_t(stack); s.p = pce::I; s.pc = std::uint16_t(pc);
        pce::push(bus, s, 0x12); pce::push(bus, s, 0x33);          // return to $1234
        return s;
    }
    void ret(pce::Cpu& s) { const int lo = pce::pop(bus, s), hi = pce::pop(bus, s); s.pc = std::uint16_t((lo | hi << 8) + 1); }

    // The animation task that carries a beam across the field.
    void fly_beam() {
        auto s = cpu(0x70, 0x79EA, 0x70); const int task = 20, me = work(0x20AE);
        work(0x202C) = task; s.x = task;
        work(0x272C + task) = work(0x35BC); work(0x2752 + task) = std::uint8_t(me); work(0x2778 + task) = work(0x20AF); work(0x285C + task) = 1;
        for (int i = 0; i < 4000000 && s.pc != 0x7A0E; ++i) {
            if (s.pc == 0x54C4) { ret(s); continue; }
            if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) { gave_up = true; return; }
        }
        if (s.pc != 0x7A0E) gave_up = true;
    }

    // Runs until one of the stop addresses comes up (after the first instruction).
    int run(pce::Cpu s, std::set<int> stops) {
        log.clear(); gave_up = false; stops.insert(0x1234);
        const std::span<const std::uint8_t> view{ram(), bus.bytes->size()};
        const auto say = [&](Event e) { log.push_back({e, scene(view, e.cue)}); };
        for (long i = 0; i < 6000000; ++i) {
            const int pc = s.pc, bank = s.mpr[3];
            if (i && stops.count(pc) && (pc < 0x6000 || bank == 0x6F)) { carry = s.p & pce::C; return pc; }
            bool skip = true;
            if (pc == 0x54C4) {                                    // let walkers take their step
                for (int who = 0; who < combatant_count; ++who) {
                    const int task = ram()[memory::stats(0xEB4A + who)]; auto& order = work(0x2752 + task);
                    if (task > 24 || (order & 0x80)) continue;
                    say({Cue::step, order, who}); move(who, order); order = 0xFF;
                }
            } else if (bank == 0x70 && pc == 0x6CEA) {             // takes the sprite away
            } else if (const auto event = original_cue(view, pc, bank, s.a, s.x, s.y)) {
                say(*event);
                switch (event->cue) {
                case Cue::projectile:
                    if (const int a = event->value; a == 0x09 || a == 0x38 || a == 0xFB || a == 0xFC) { const auto keep = work(0x202C); fly_beam(); work(0x202C) = keep; }
                    break;
                case Cue::flash: if ((event->value & 15) == reaction::knocked_back) move(event->who, event->value >> 4); break;
                case Cue::tremble: case Cue::remove: skip = false; break;       // these run
                case Cue::create: work(0x20AF) = std::uint8_t(event->who); s.pc = 0x72F8; continue;   // the arrival itself is up to the disc's scripts
                default: break;
                }
            } else skip = !(bank != 0x6F || (pc != 0x7E66 && pc != 0x7E3A)) ;
            if (skip) { ret(s); continue; }
            trail[i % 24] = {pc, bank};
            try { if (pce::interpret_step(bus, s, ~0ULL) != pce::Exit::executed) { gave_up = true; last = i; return -1; } }
            catch (const pce::Fault&) { gave_up = true; last = i; return -1; }
        }
        gave_up = true; return -1;
    }
    void move(int who, int way) {
        ram()[memory::stats(0xE817 + who)] += offsets[way & 7].x; ram()[memory::stats(0xE824 + who)] += offsets[way & 7].y;
    }
};

// ED_OFF_FIELD=1 also puts some enemies half outside the field, as copies in the
// original can be. There the original reads stray memory, so a few turns differ.
const bool off_field = std::getenv("ED_OFF_FIELD") != nullptr;

struct World {
    std::mt19937 g;
    unsigned below(unsigned n) { return unsigned(g() % n); }
    bool one_in(unsigned n) { return below(n) == 0; }
    std::uint8_t byte() { return std::uint8_t(g()); }
    std::uint16_t stat() { return std::uint16_t(one_in(12) ? g() : below(one_in(3) ? 60 : 700)); }

    // A battle like the game could produce, with the odd extreme value.
    BattleState battle(bool enemy_turn) {
        BattleState s;
        std::shuffle(s.field.marching_order.begin(), s.field.marching_order.end(), g);
        s.field.party_turn = std::uint8_t(below(5));
        const unsigned crowd = 1 + below(8), members = 1 + below(5);
        for (int who = 0; who < combatant_count; ++who) {
            auto& c = s.field.combatants[who];
            const bool party = is_party(who);
            c.type = std::uint8_t(party ? (who == 0 ? 1 : 2 + below(9)) : one_in(25) ? ignored_enemy_type : 0x20 + below(200));
            if (party ? who >= int(members) : who - party_slots >= int(crowd)) c.type = 0;
            c.status = std::uint8_t((one_in(7) ? status::defeated : 0) | (one_in(6) ? 1 << below(7) : 0));
            c.marks = std::uint8_t(one_in(3) ? byte() & 0x43 : 0);
            c.habits = std::uint8_t(one_in(4) ? 0 : byte() & 0x3F);
            c.status_turns = std::uint8_t(below(4)); c.slowed = 0;
            c.intelligence = stat(); c.attack = stat(); c.defense = stat(); c.agility = stat(); c.base_attack = stat(); c.base_defense = stat();
            c.max_hp = std::uint16_t(one_in(10) ? g() : 1 + below(999));
            c.hp = std::uint16_t(c.max_hp ? (one_in(3) ? below(c.max_hp / 4 + 1) : below(c.max_hp + 1)) : 0);
            if (c.status & status::defeated) { c.status = status::defeated; c.hp = 0; }
            c.action_points = byte(); c.initiative = byte(); c.level = std::uint8_t(below(80));
            c.weapon = std::uint8_t(one_in(4) ? 0x24 : one_in(4) ? 0x1C : below(0x40)); c.weapon_range = std::uint8_t(1 + below(one_in(3) ? 16 : 3)); c.attack_cost = std::uint8_t(1 + below(6));
            c.victim = std::uint8_t(one_in(3) ? (party ? 5 + below(8) : below(5)) : nobody);
            for (auto& a : c.actions) a = std::uint8_t(party ? below(0x17) : one_in(3) ? 0x1F + below(4) : 0x1F + below(26));
            if (party && one_in(3)) c.actions[0] = std::uint8_t(below(2));
            for (auto& i : c.bag) i = std::uint8_t(one_in(30) ? 0x63 : below(0x60));
            for (int tries = 0; tries < 30; ++tries) {              // somewhere free, usually
                c.width = std::uint8_t(party ? 2 : 1 + below(4)); c.height = std::uint8_t(party ? 2 : 1 + below(4));
                c.x = std::uint8_t(below(field_width - c.width + 1)); c.y = std::uint8_t(below(field_height - c.height + 1));
                if (one_in(2) && who) {                             // often right beside someone
                    const auto& o = s.field.combatants[below(who)];
                    c.x = std::uint8_t(std::clamp<int>(o.x + int(below(7)) - 3, 0, field_width - c.width)); c.y = std::uint8_t(std::clamp<int>(o.y + int(below(7)) - 3, 0, field_height - c.height));
                }
                bool free = true;
                for (int i = 0; i < who; ++i) free &= !s.field.combatants[i].present() || !overlaps(box_of(c), box_of(s.field.combatants[i]));
                if (free) break;
                if (tries == 29) c.type = 0;
            }
            if (off_field && !party && one_in(30)) c.x = std::uint8_t(0 - 1 - below(2));      // copied half off the field
        }
        s.random = {byte(), byte(), byte()};
        s.critical_charge = std::uint8_t(below(one_in(2) ? 60 : 200));
        do s.actor = std::uint8_t(enemy_turn ? party_slots + below(8) : below(5)); while (!s.field.combatants[s.actor].present() && !one_in(40));
        auto& me = s.field.combatants[s.actor];
        if (!me.present()) { s.actor = enemy_turn ? 5 : 0; s.field.combatants[s.actor].type = enemy_turn ? 0x70 : 1; }
        if (!one_in(30)) me.status &= ~(status::defeated | status::asleep | status::frozen);
        s.target = std::uint8_t(below(combatant_count));
        s.points = std::uint8_t(one_in(4) ? below(6) : below(60)); s.actor_type = me.type; s.actor_range = me.weapon_range;
        s.points_last_pass = one_in(3) ? s.points : byte(); s.idle_passes = std::uint8_t(below(33));
        s.auto_battle = !one_in(4); s.piercing_beam = one_in(2); s.second_sprite = std::uint8_t(one_in(4) ? 0x80 + below(2) : 0x8E + below(2)); s.area_rank = std::uint8_t(below(20));
        s.best_cell = {std::uint8_t(below(field_width)), std::uint8_t(below(field_height))};
        s.action_cost = 0; s.item_uses = std::uint8_t(one_in(20)); s.item_user = 0; s.item = 0;
        s.amount = 0; s.action = 0; s.action_message = 0;
        return s;
    }
};

int main(int argc, char** argv) {
    if (argc < 3) { std::puts("usage: verify_engine SNAPSHOT CASES [seed]"); return 2; }
    Original game(argv[1]); World world{std::mt19937(argc > 3 ? std::atoi(argv[3]) : 1994)};
    std::map<std::string, std::array<long, 2>> tally; std::map<int, long> action_seen; long wrong = 0, shown = 0, frozen = 0;

    enum Kind { start_of_turn, enemy, party, action, item, melee, escape, kinds };
    const char* names[] = {"start of a turn", "enemy decision", "party decision", "action", "item", "player attack", "escape"};
    for (long n = 0; n < std::atol(argv[2]); ++n) {
        const int kind = int(n % kinds);
        int number = 0; bool by_enemy = world.one_in(2);
        if (kind == enemy) by_enemy = true;
        if (kind == party || kind == melee || kind == escape || kind == item) by_enemy = false;
        if (kind == action) { number = int(n / kinds % action_count); by_enemy = number >= 0x17; }
        auto s = world.battle(by_enemy);
        if (kind == item) {
            static const int items[] = {0x43,0x44,0x46,0x47,0x4B,0x4E,0x4F,0x57,0x58,0x59,0x5A,0x5B,0x5C,0x64,0x20};
            number = items[n / kinds % 15]; s.item = std::uint8_t(number); s.item_uses = 0;
            do s.item_user = std::uint8_t(world.below(5)); while (!s.field.combatants[s.item_user].present());
            s.actor = 0x80;                                        // the menu parks the actor here
        }
        if (kind == action) s.points = std::uint8_t(world.below(80));
        if (kind == escape) s.points = 0;
        if (kind == action && number == 1 && world.one_in(2)) {     // the bow with the piercing beam, often from the top row
            auto& me = s.field.combatants[s.actor]; me.weapon = 0x24; s.piercing_beam = true;
            me.weapon_range = s.actor_range = 16; me.attack_cost = 1; me.hp = me.max_hp; s.points = 50; me.victim = nobody;
            if (world.one_in(2)) me.y = 0;
        }

        game.restore(); auto* ram = game.ram();
        memory::write(s, [&](std::uint32_t at, std::uint8_t v) { ram[at] = v; });
        ram[memory::random_entropy] = s.random.entropy; game.work(0x35B7) = s.auto_battle;
        game.work(0x2CC2) = s.second_sprite;
        ram[memory::stats(0xECFF)] = s.piercing_beam ? 2 : 0;
        for (int who = 0; who < combatant_count; ++who) ram[memory::stats(0xEB4A + who)] = std::uint8_t(who);
        for (int t = 0; t < 26; ++t) game.work(0x2752 + t) = 0xFF;
        const auto before = s;

        Recorder ours{s}; BattleEngine engine(s, ours); pce::Cpu cpu; int end = 0; bool same_end = true;
        const auto expect = [&](Next next, int again, int over) {
            const int want = next == Next::again ? again : next == Next::turn_over ? over : 0x6439; same_end = end == want; };
        switch (kind) {
        case start_of_turn: {
            const auto next = engine.begin_turn();
            end = game.run(game.cpu(0x6F, 0x63A5), {0x669D, 0x64CB, 0x640B});
            expect(next, by_enemy ? 0x669D : 0x64CB, 0x640B); break; }
        case enemy: { auto next = engine.enemy_pass(); if (next == Next::arrival) next = engine.finish_enemy_pass(); end = game.run(game.cpu(0x6F, 0x669D), {0x669D, 0x640B}); expect(next, 0x669D, 0x640B); break; }
        case party: { const auto next = engine.party_pass(); end = game.run(game.cpu(0x6F, 0x64CB), {0x64CB, 0x640B, 0x6439}); expect(next, 0x64CB, 0x640B); break; }
        case action: {
            const bool ok = engine.run_action(number); cpu = game.cpu(0x6F, 0x6E5B); game.work(0x35BC) = std::uint8_t(number); cpu.x = 0;
            end = game.run(cpu, {}); same_end = end == 0x1234 && ok != game.carry; break; }
        case item: {
            const bool ok = engine.use_item(); cpu = game.cpu(0x6F, 0x6B0A); cpu.a = std::uint8_t(number); cpu.x = 0;
            end = game.run(cpu, {0x6B38, 0x6B1D}); same_end = end == 0x6B1D ? !ok : end == 0x6B38 && ok != game.carry; break; }
        case melee: engine.attack_target(); end = game.run(game.cpu(0x6F, 0x71BB), {}); same_end = end == 0x1234; break;
        case escape: engine.try_escape(); end = game.run(game.cpu(0x6F, 0x6B9C), {0x6A43}); break;
        }

        std::string what = names[kind]; auto& t = tally[what]; ++t[0];
        if (kind == action) ++action_seen[number];
        std::string problem;
        if (game.gave_up) problem = "original did not finish";
        else if (!same_end) problem = "ended differently";
        if (problem.empty() && ours.log != game.log) problem = "different events";
        if (problem.empty()) memory::write(s, [&](std::uint32_t at, std::uint8_t v) {
            if (kind == item && at == memory::in_code(0x6F, 0x6AA6)) return;
            if (ram[at] != v && problem.empty()) { char text[80]; std::snprintf(text, sizeof text, "%02X:%04X is %02X, C++ says %02X", at >> 13, at & 0x1FFF, ram[at], v); problem = text; } });
        if (problem.empty()) continue;
        // The original can freeze when a copied enemy stands outside the field. The C++ doesn't.
        if (game.gave_up && before.actor < combatant_count && before.field.combatants[before.actor].x > 128) { ++frozen; continue; }
        ++wrong; ++t[1];
        if (shown++ >= (argc > 4 ? std::atoi(argv[4]) : 6)) continue;
        const auto& me = before.field.combatants[before.actor < 13 ? before.actor : 0];
        std::printf("MISMATCH case %ld %s %02X: %s (end %04X, actor %d, status %02X habits %02X actions %02X %02X %02X %02X points %d)\n", n, names[kind], number, problem.c_str(), end,
            before.actor, me.status, me.habits, me.actions[0], me.actions[1], me.actions[2], me.actions[3], before.points);
        if (game.gave_up) { std::printf("  path:"); for (long i = std::max(0L, game.last - 23); i <= game.last; ++i) std::printf(" %02X:%04X", game.trail[i % 24].second, game.trail[i % 24].first); std::puts(""); }
        if (std::getenv("ED_DUMP")) for (int i = 0; i < 13; ++i) { const auto& c = before.field.combatants[i]; if (c.present()) std::printf("   [%d] type %02X at %d,%d %dx%d hp %d/%d status %02X victim %d range %d\n", i, c.type, c.x, c.y, c.width, c.height, c.hp, c.max_hp, c.status, c.victim, c.weapon_range); }
        const auto print = [](const char* side, const Log& log, std::size_t from) { std::printf("  %s:", side);
            for (std::size_t i = from; i < std::min(log.size(), from + 9); ++i) std::printf(" %s(%X,%d)", cue_names[int(log[i].event.cue)], log[i].event.value, log[i].event.who); std::puts(""); };
        std::size_t split = 0; while (split < ours.log.size() && split < game.log.size() && ours.log[split] == game.log[split]) ++split;
        split = split > 2 ? split - 2 : 0; print("game", game.log, split); print("C++ ", ours.log, split);
    }
    for (const auto& [name, t] : tally) std::printf("%-18s %8ld cases %6ld mismatches\n", name.c_str(), t[0], t[1]);
    std::printf("%zu different actions tried\n", action_seen.size());
    if (frozen) std::printf("%ld cases froze the original\n", frozen);
    return wrong != 0;
}
