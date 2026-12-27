// Mods that are written in JavaScript: loads them, turns the scripts they describe into the game's
// bytecode (port/mod_scripts.hpp keeps those), and calls their hooks while somebody plays.
//
// A mod can do nothing but what is given to it here: there are no files, no network and no clock,
// and its random numbers come out of the game's state. Whatever goes wrong in one switches only
// that mod off, until the mods are loaded again. This header doesn't show anything of QuickJS.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ed::modding {

// What the page Mods says about one.
struct About {
    std::string folder, name, author, version, description;          // from mod.json; `name` is the folder's without it
    std::string problem;                                             // file, line and what is wrong
    int scripts = 0, hooks = 0; bool has_code = false;
    std::vector<std::string> clashes;                                // "03/13/02/2a, also changed by ..."
    std::string line() const;                                        // all that in a sentence or two
};
About about(const std::filesystem::path& folder);                    // without running anything

// The developers' check of the dump: every script in a file is put together again and compared.
struct Checked { int scripts = 0, texts = 0, same = 0; std::vector<std::string> different; std::string problem; };
using Expect = std::function<std::string(const std::string& id, const std::vector<std::pair<int, std::vector<std::uint8_t>>>& parts, const std::vector<std::pair<int, std::string>>& texts)>;      // "" if it is right
Checked check_dump(const std::string& file_name, const std::string& text, const std::function<int(const std::string& id)>& start_of, const Expect&);

class JsMods {
public:
    JsMods(); ~JsMods();
    JsMods(const JsMods&) = delete;
    struct Folder { std::string name; std::filesystem::path path; };
    void load(const std::vector<Folder>&);                           // those that are on, in their order; forgets the ones before
    std::vector<About> mods;
    const About* find(const std::string& folder) const;
    bool any_hooks() const { return hooks_ > 0; }

    // While somebody plays. `ram` is all of the console's memory.
    void watch(std::span<std::uint8_t> ram);                         // once for every picture
    void item_used(int item, int slot);                              // told to the mods at the next picture
    int change_damage(std::span<std::uint8_t> ram, int attacker, int target, int amount, bool magic);
    void forget();                                                   // after a saved state was loaded: nothing has just happened
    std::string take_message();                                      // for the player, or ""

    // How the mods learn names, and what "one bag for everybody" changes.
    std::function<std::string(int item)> item_name;
    std::function<std::string(int number)> place_name;
    std::function<std::string(int number, bool enemy)> person_name;  // somebody of the party by who it is, an enemy by the place in the fight
    std::function<bool()> shared_bag;
    std::filesystem::path log;                                       // what mods write with game.log, and errors
private:
    struct Impl; std::unique_ptr<Impl> impl_; int hooks_ = 0;
};

} // namespace ed::modding
