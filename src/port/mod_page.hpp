// The page "Mods" of the F1 menu: every folder in mods/ with what it is and does, where it stands
// in the order, what went wrong in it, and the two actions below.
#pragma once
#include "../modding/script_export.hpp"
#include "live_rules.hpp"
#include "pce/desktop_menu.hpp"
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

namespace ed::mod_page {

using Item = pce::DesktopMenuItem;
inline constexpr const char *reload = "mods.reload", *write_out = "mods.write_out";

inline std::vector<Item> items(const LiveRules& rules) {
    std::vector<Item> out; int on = 0; for (const auto& m : rules.mods.mods) on += m.on;
    int at = 0;
    for (const auto& m : rules.mods.mods) {
        const auto* running = m.on ? rules.js.find(m.name) : nullptr; const auto about = running ? *running : modding::about(rules.mods.folder(m.name));
        Item i; i.id = "mod." + m.name; i.section = "Mods"; i.label = about.name.empty() ? m.name : about.name; if (!about.problem.empty()) i.label += ": a mistake";
        i.choices = {"Off", "On"}; i.max = 1; i.value = m.on; i.original = 0;
        // With several, the menu says which comes when: the later one wins.
        if (const int places = on + !m.on; places > 1) { i.choices.pop_back(); for (int n = 1; n <= places; ++n) i.choices.push_back("On, number " + std::to_string(n)); i.max = places; i.value = m.on ? ++at : 0; }
        i.next_launch = ModFolders::has_files(rules.mods.folder(m.name)) || !about.has_code;
        i.help = about.line(); if (i.help.empty()) i.help = "A folder in mods"; if (i.next_launch && about.problem.empty()) i.help += about.has_code ? ". Its other files count from the next start" : ". Counts from the next start";
        out.push_back(std::move(i));
    }
    const auto action = [&](const char* id, const char* label, const char* help) { Item i; i.kind = Item::Kind::action; i.id = id; i.section = "Mods"; i.label = label; i.help = help; out.push_back(std::move(i)); };
    action(reload, "Reload mods", "Reads the scripts of all mods again, after you have changed one");
    action(write_out, "Write out the game's scripts", "As JavaScript, from your own disc into mods/game-scripts, to read and to copy from. A few seconds");
    return out;
}
// Puts the page's lines anew into the menu, in the place of the old ones; the same line stays chosen.
inline void refresh(std::vector<Item>& menu, std::size_t& selected, const LiveRules& rules) {
    const auto chosen = selected < menu.size() ? menu[selected].id : std::string(); const auto ours = [](const Item& i) { return i.section == "Mods"; };
    const auto first = std::find_if(menu.begin(), menu.end(), ours) - menu.begin(); std::erase_if(menu, ours);
    auto fresh = items(rules); menu.insert(menu.begin() + std::min<std::ptrdiff_t>(first, std::ptrdiff_t(menu.size())), fresh.begin(), fresh.end());
    for (std::size_t i = 0; i < menu.size(); ++i) if (menu[i].id == chosen) selected = i;
}
// The file of the disc's data track, by its cue sheet.
inline std::filesystem::path data_track(const std::filesystem::path& cue) {
    std::ifstream list(cue); std::string line, file;
    while (std::getline(list, line)) {
        if (const auto a = line.find('"'), b = line.rfind('"'); line.find("FILE") != line.npos && a != line.npos && b > a) file = line.substr(a + 1, b - a - 1);
        else if (line.find("MODE1/2048") != line.npos) break;
    }
    return cue.parent_path() / std::filesystem::path(std::u8string(file.begin(), file.end()));
}
inline bool is_mod(const Item& i) { return i.id.starts_with("mod."); }
inline void choose(LiveRules& rules, const Item& i) {
    const auto name = i.id.substr(4); const bool was_on = std::any_of(rules.mods.mods.begin(), rules.mods.mods.end(), [&](const auto& m) { return m.name == name && m.on; });
    rules.mods.put(name, !was_on && i.value == 1 ? 1000 : int(i.value)); rules.load_js();      // one that is switched on comes last at first
}
// True if the action is one of ours. `note` is what to tell.
inline bool act(LiveRules& rules, const std::string& action, const std::filesystem::path& cue, std::string& note) {
    if (action == reload) {
        rules.mods.load(rules.folder()); rules.load_js(); int scripts = 0, hooks = 0; note.clear();
        for (const auto& m : rules.js.mods) { scripts += m.scripts; hooks += m.hooks; if (!m.problem.empty() && note.empty()) note = m.name + ": " + m.problem; }
        if (note.empty()) note = scripts || hooks ? "Read again: " + std::to_string(scripts) + (scripts == 1 ? " script, " : " scripts, ") + std::to_string(hooks) + (hooks == 1 ? " hook" : " hooks") : "Read again. No mod with scripts is on";
        return true;
    }
    if (action == write_out) { note = modding::write_out_scripts(data_track(cue), rules.folder()); return true; }
    return false;
}

} // namespace ed::mod_page
