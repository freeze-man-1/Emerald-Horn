// What things do, in plain words. Made from the rules and the item's own numbers,
// so a mod that changes them changes the words too.
#pragma once
#include "party.hpp"
#include "turns.hpp"
#include <string>
#include <vector>

namespace ed {

// At most two lines of about 45 letters. Empty if there is nothing to say.
std::vector<std::string> describe_item(const ItemInfo&, int number, bool of_the_story);
// What a member's spell does, or empty for what isn't magic, and what it costs.
std::string describe_action(int action, const std::vector<DataChange>& = {});
int action_cost(int action, const std::vector<DataChange>& = {});

} // namespace ed
