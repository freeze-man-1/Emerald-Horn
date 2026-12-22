// What the player sees and hears during a turn. The rules announce each moment
// in order; whoever implements Stage shows it.
#pragma once
#include "battlefield.hpp"

namespace ed {

enum class Cue : std::uint8_t {
    message,            // value = message number, who = whose name it uses
    speech,             // make room in the text window for a spoken line
    sound,              // value = sound number
    wait,               // value = frames
    wait_for_reader,    // hold until the last message has been read
    name_action,        // show the current action's name
    name_item,          // show the item being used
    actor_glows,        // the caster's effect
    projectile,         // something flies from the actor to the target
    target_glows,       // an effect on the target
    finish_effects,     // wait for running effects to end
    refresh_panel,      // redraw a party member's HP and status
    show_number,        // set the number the next message prints
    flash,              // value = how the target reacts, see `reaction`
    shake,              // the target shakes; value = strength << 4 | speed
    tremble,            // one shudder of a self-destruct
    step,               // `who` takes one step; value = direction
    remove,             // a defeated combatant leaves the field
    create,             // a summoned, copied or revived enemy arrives in slot `who`
};

namespace reaction {
inline constexpr int helped = 8, hindered = 9, falls = 10, hurt = 11, knocked_back = 14;
}

class Stage {
public:
    virtual ~Stage() = default;
    virtual void cue(Cue, int value, int who) = 0;
};

} // namespace ed
