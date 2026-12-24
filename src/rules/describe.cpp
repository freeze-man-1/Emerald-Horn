#include "describe.hpp"
#include "engine.hpp"

namespace ed {
namespace {

std::string plus(int n) { return (n < 0 ? "-" : "+") + std::to_string(n < 0 ? -n : n); }

// Things to use, by number: the same cases as BattleEngine::use_item, and outside a battle.
std::vector<std::string> use(int number) {
    switch (number) {
    case 0x43: return {"Heals 50 HP.", "In battle, whoever needs it most."};
    case 0x44: return {"Heals 120 HP.", "In battle, whoever needs it most."};
    case 0x45: return {"Everybody gets all HP back.", "Not in battle."};
    case 0x46: case 0x4F: return {"Heals one of you completely.", "In battle, whoever needs it most."};
    case 0x47: return {"In battle: an earthquake.", "500 damage to every enemy."};
    case 0x4B: return {"In battle: cures one of you", "of sleep, confusion and the like."};
    case 0x4E: return {"In battle: an enemy next to one of you", "walks off and sleeps. Not the big ones."};
    case 0x57: return {"INT +80 for whoever eats it,", "until the battle ends."};
    case 0x58: return {"STR +100 for whoever eats it,", "until the battle ends."};
    case 0x59: return {"DEF +500 for whoever eats it,", "until the battle ends."};
    case 0x5A: return {"HP +200 for whoever eats it,", "until the battle ends."};
    case 0x5B: return {"AGL +80 for whoever eats it,", "until the battle ends."};
    case 0x5C: return {"15 more points a turn for whoever eats it,", "until the battle ends."};
    case 0x5D: return {"INT +50, for good."};
    case 0x5E: return {"STR +50, for good."};
    case 0x5F: return {"DEF +200, for good."};
    case 0x60: return {"HP +100, for good."};
    case 0x61: return {"AGL +50, for good."};
    case 0x62: return {"5 more points a turn, for good."};
    case 0x63: return {"Works by itself: saves one of you who falls,", "with all HP. Used up once."};
    case 0x64: return {"Everybody gets all HP back,", "in battle too."};
    }
    return {};
}

} // namespace

std::vector<std::string> describe_item(const ItemInfo& i, int number, bool of_the_story) {
    if (of_the_story) return {"Needed for the story. It can't be lost."};
    if (number <= 0 || number >= item_count) return {};
    if (auto lines = use(number); !lines.empty()) return lines;
    if (!(i.kind & 15)) return {i.price ? "Can't be used. Sell it, or give it to" : "Can't be used or sold.", i.price ? "somebody who asks for it." : ""};
    std::string first = i.kind & item_kind::weapon ? "Weapon" : i.kind & item_kind::armor ? "Armor" : i.kind & item_kind::shield ? "Shield, ring or bracelet" : "Helmet", more;
    const auto add = [&](const char* what, int by) { if (by) more += (more.empty() ? "" : ", ") + std::string(what) + " " + plus(by); };
    if (i.effect == ItemEffect::attack) add("STR", i.amount);
    if (i.effect == ItemEffect::defense) add("DEF", i.amount);
    add("INT", i.intelligence); add("AGL", i.agility); add("points", i.action_points);
    first += more.empty() ? "." : ": " + more + ".";
    if (!(i.kind & item_kind::weapon)) return {first};
    const std::string cost = "An attack costs " + std::to_string(i.attack_cost) + (i.attack_cost == 1 ? " point." : " points.");
    return {first, cost + (i.range >= 10 ? " Allies shoot from afar." : i.range > 1 ? " Allies reach " + std::to_string(i.range) + " squares." : "")};
}

int action_cost(int action, const std::vector<DataChange>& changes) {
    if (action < 0 || action >= action_count) return 0;
    int cost = action_info(action).cost;
    for (const auto& c : changes) if (c.kind == DataChange::action && c.number == action && c.field == DataChange::cost) cost = int(c.value);
    return cost;
}

std::string describe_action(int action, const std::vector<DataChange>& changes) {
    if (action < 2 || action > 0x16) return {};
    int amount = action_info(action).amount;
    for (const auto& c : changes) if (c.kind == DataChange::action && c.number == action && c.field == DataChange::amount) amount = int(c.value);
    const auto n = std::to_string(amount);
    switch (action) {
    case 0x02: case 0x03: case 0x04: return amount >= 9999 ? "heals one of you completely" : "heals one of you, " + n + " HP";
    case 0x05: case 0x07: return n + " damage to one enemy";
    case 0x06: case 0x08: return n + " damage to every enemy";
    case 0x09: return n + " or 2500 damage straight ahead";
    case 0x0A: return "one of you gets 4 more points";
    case 0x0B: return "everybody gets 5 more points";
    case 0x0C: return "one of you hits a quarter harder";
    case 0x0D: return "everybody hits a quarter harder";
    case 0x0E: return "one of you has half more DEF";
    case 0x0F: return "everybody has twice the DEF";
    case 0x10: return "hides one of you from enemies";
    case 0x11: return "calls a creature to help you";
    case 0x12: return "confuses one enemy";
    case 0x13: return "enemies may sleep for 2 turns";
    case 0x14: return "slows every enemy";
    case 0x15: return "cures one of you";
    case 0x16: return "cures everybody";
    }
    return {};
}

} // namespace ed
