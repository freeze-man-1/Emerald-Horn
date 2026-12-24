// The pictures of the launcher and the menu come from the player's own disc: the
// blue marble of the title and the lettering of the game's menu. Also who is in
// the party of the newest save, with the names from the disc.
#pragma once
#include "canvas.hpp"
#include <filesystem>
#include <optional>

namespace ed::window {

struct Art { Picture title, marble, logo; };                         // marble: the title's background alone
// `data_track`: the file with the disc's data. Whatever isn't found there stays empty.
Art read_art(const std::filesystem::path& data_track);

struct SavedParty {
    struct Member { std::string name; int level = 0, hp = 0, max_hp = 0; };      // level 0, max_hp 0: not known
    std::vector<Member> members; std::string place; int minutes = 0, file = 0, files = 0;
};
std::optional<SavedParty> newest_save(const std::filesystem::path& data_track, const std::filesystem::path& backup_memory);

} // namespace ed::window
