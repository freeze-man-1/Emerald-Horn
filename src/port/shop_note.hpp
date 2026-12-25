// What a shop's list or the Equip menu has the cursor on, for shop_panel.hpp.
#pragma once
#include <array>

namespace ed::shop_note {
enum Mode { in_shop, member };
struct Note { Mode mode = in_shop; int number = 0, slot = 0, worn = 0, count = 0, pictures = 0; std::array<int, 6> goods{}; };      // `goods`: the rows one sees
inline Note note;
} // namespace ed::shop_note
