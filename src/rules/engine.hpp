// A whole battle turn: who does what, to whom, and what comes of it.
#pragma once
#include "battle.hpp"
#include "paths.hpp"
#include "stage.hpp"
#include "turns.hpp"
#include <vector>

namespace ed {

struct BattleState {
    Battlefield field;
    Random random;
    std::uint8_t critical_charge = 0;
    Outcome outcome = Outcome::fighting;

    std::uint8_t actor = 0, target = 0;
    std::uint8_t points = 0;                 // action points left this turn
    std::uint8_t actor_type = 0, actor_range = 0;
    bool auto_battle = false;                // the computer plays Atrushan too
    bool you_decide = false;                 // an extra: the player also moves the others
    std::uint8_t ordered = 0, ordered_target = 0xFF;      // and tells them what to do: an action, and for whom
    bool piercing_beam = false;              // story flag: weapon $24 hits everyone in its path
    std::uint8_t area_rank = 0;              // how dangerous this area is

    std::uint8_t action = 0, action_cost = 0, action_message = 0;
    std::uint16_t amount = 0;                // damage or healing
    bool critical = false;
    std::uint8_t item_uses = 0;              // non-zero while an item supplies the effect
    std::uint8_t item_user = 0, item = 0;

    std::uint8_t points_last_pass = 0, idle_passes = 0;   // stops an enemy that gets nowhere
    std::uint8_t second_sprite = 0x8E;       // flags of the second sprite: the $24 beam reads them by mistake
    BestCell best_cell;
    bool operator==(const BattleState&) const = default;
};

struct ActionInfo { std::uint8_t cost, message; std::uint16_t amount; };   // cost 0 = everything left
inline constexpr int action_count = 57;
const ActionInfo& action_info(int action);

// What an ally the player moves can be told to do: their own actions, each once. 1 is an attack
// with the weapon, from as far as it reaches; Tamrin always knows how to heal unless she fights.
enum class Aim { nobody, enemy, member };
std::vector<int> orders_for(const Combatant&);
Aim aim_of(int action);

// `arrival`: someone new just joined. Their numbers come from the disc, so once
// they are known the pass goes on with finish_enemy_pass().
enum class Next { again, turn_over, manual, arrival };

class BattleEngine {
public:
    BattleEngine(BattleState& state, Stage& stage, const Tuning& tuning = {})
        : s(state), stage(stage), tuning(tuning) {}

    // Start of a turn: statuses wear off, and a sleeping or frozen fighter loses it.
    Next begin_turn();
    // One decision and its result. Called until the turn is over.
    Next enemy_pass();
    Next finish_enemy_pass();
    Next party_pass();
    // Atrushan walks into an enemy under the player's control.
    bool attack_target();
    // Uses s.item from s.item_user's bag. True if it did something.
    bool use_item();
    bool try_escape();
    // An extra: Atrushan as a dragon (dragon.hpp). False if he can't.
    bool dragon_attack(int which);

    // --- pieces of the above, also useful to mods ---
    struct Found { bool yes; int who; };
    enum class Look { party, opponents_of_party };
    Found look_around(int from, int range, Look);
    std::optional<int> random_party_member();
    std::optional<int> random_enemy();
    std::optional<int> pick_enemy_for_spell();
    std::optional<int> neediest_member();
    bool run_action(int action);
    bool try_random_action();
    bool spend(int cost) { return spend_action_points(s.points, std::uint8_t(cost)); }
    void heal_target();
    void resolve_attack(bool apply_damage = true);
    void magic_damage();
    void mark_beam_path();

private:
    BattleState& s;
    Stage& stage;
    Tuning tuning;
    int aim_width_ = 0;
    bool arrival_ = false;

    Combatant& at(int who) { return s.field.combatants[who]; }
    Combatant& me() { return at(s.actor); }
    Combatant& target() { return at(s.target); }

    void cue(Cue c, int value = 0, int who = 0) { stage.cue(c, value, who); }
    void message(int number, int who) { cue(Cue::message, number, who); }
    void message_on_target(int number) { message(number, s.target); }
    void sound(int number) { cue(Cue::sound, number); }
    void flash(int how) { cue(Cue::flash, how, s.target); }
    void refresh_panel(int who) { if (is_party(who)) cue(Cue::refresh_panel, 0, who); }
    void name_it();
    void cast_on_everyone();
    template <class F> void each_enemy(F f) { each(party_slots, combatant_count, f); }
    template <class F> void each_member(F f) { each(0, party_slots, f); }
    template <class F> void each(int first, int last, F f) {
        for (int who = first; who < last; ++who) if (at(who).standing()) { s.target = std::uint8_t(who); f(); }
    }

    void validate_victim();
    void end_statuses();
    bool magic_check() { return magic_hits(me().intelligence, target().intelligence, s.random); }
    int hp_part(int who, int shift) { return at(who).max_hp >> shift; }
    int distance_to(int who);
    static Box reach(const Combatant&, int range);

    void walk(const Path&, int stop_short = 0);
    void walk_free(int who, const Path&);
    Next caster_turn(std::optional<int> retreat_limit);
    Next approach(const std::optional<Path>&);
    Next walk_or_pass(const std::optional<Path>&);
    Next pass();
    void idle_line();
    bool party_attack();
    bool enemy_attack();
    void area_attack();
    void finish_damage();
    bool auto_revive();
    void defeat_target();
    void remove_target();
    bool finish_action();
    bool perform(int action);
    bool heal_member();
    Next follow_order();
    bool use_healing_item();
    bool stat_item(std::uint16_t Combatant::* stat, bool also_hp = false);
    bool beam(bool enemy);
    bool self_destruct();
    bool sleep_item();
    std::optional<int> free_enemy_slot();
};

} // namespace ed
