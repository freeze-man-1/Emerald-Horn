// "Write out the game's scripts": from the player's own disc into mods/game-scripts/.
#pragma once
#include "script_dump.hpp"
#include <functional>
#include <string>

namespace ed::modding {

inline constexpr const char* dump_folder = "game-scripts";       // in mods/; never loaded, see ModFolders in port/settings.hpp

struct DiscScripts { int area; AreaScripts scripts; std::map<int, Lines> texts; };
// Reads every area of the English data track. `part`: how far it is, from 0 to 1.
void each_area(const std::filesystem::path& disc, const std::function<void(DiscScripts&&, const std::function<std::string(int)>& place)>& what, const std::function<void(double)>& part = {});
// Returns what to tell the player.
std::string write_out_scripts(const std::filesystem::path& disc, const std::filesystem::path& mods, const std::function<void(double)>& part = {});

} // namespace ed::modding
