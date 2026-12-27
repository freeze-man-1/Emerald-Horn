// Where the rules ask mods (src/modding/js_mods.cpp). Empty as long as no mod wants to know.
#pragma once
#include <functional>

namespace ed::mod_hooks {

inline std::function<int(int attacker, int target, int amount, bool magic)> change_damage;      // slots: 0 to 4 the party, then the enemies
inline std::function<void(int item, int slot)> item_used;

inline int damage(int attacker, int target, int amount, bool magic) { return change_damage ? change_damage(attacker, target, amount, magic) : amount; }
inline void used(int item, int slot) { if (item_used) item_used(item, slot); }

} // namespace ed::mod_hooks
