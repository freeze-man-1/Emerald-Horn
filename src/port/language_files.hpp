// The languages that lie in the folder "languages", next to "mods": see
// translation.hpp. The game and the launcher find them the same way.
#pragma once
#include "../rules/translation.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace ed::language {

struct File { std::string name; std::filesystem::path path; unsigned number; };      // number: for the setting "language"

inline std::vector<File> files_in(const std::filesystem::path& folder) {
    std::vector<File> all; std::error_code none;
    for (std::filesystem::directory_iterator i(folder, none), end; !none && i != end; i.increment(none)) {
        if (i->path().extension() != ".po" || !i->is_regular_file(none)) continue;
        const auto stem = i->path().stem().u8string(); const std::string name(stem.begin(), stem.end());
        if (!name.empty() && name[0] != '.' && name[0] != '_') all.push_back({name, i->path(), translation::number_of(name)});
    }
    std::sort(all.begin(), all.end(), [](const File& a, const File& b) { return a.name < b.name; });
    return all;
}
inline std::unique_ptr<translation::Pack> read(const File& file) {
    std::ifstream in(file.path, std::ios::binary); if (!in) return nullptr;
    const std::string text((std::istreambuf_iterator<char>(in)), {}); auto pack = std::make_unique<translation::Pack>(); pack->name = file.name; pack->read(text); return pack;
}
// Makes the language with this number the one that is played in. Nothing happens if its file is gone, or it is English or Japanese.
inline void use(const std::filesystem::path& folder, unsigned number) {
    static std::unique_ptr<translation::Pack> kept; translation::now = nullptr; kept.reset(); if (number < 100) return;
    for (const auto& f : files_in(folder)) if (f.number == number) { kept = read(f); translation::now = kept.get(); return; }
}
// What stands in our own menus.
inline std::string say(const std::string& english) { if (translation::now) if (auto other = translation::now->words(english)) return *other; return english; }

} // namespace ed::language
