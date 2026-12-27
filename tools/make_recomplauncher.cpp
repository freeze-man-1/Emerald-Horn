// Writes recomplauncher.json: what RecompLauncher (and other launchers) read to set the game up and
// to show its settings. They come from the same list as the game's own menu. After a change there:
//     g++ -std=c++20 -Isrc tools/make_recomplauncher.cpp src/rules/*.cpp -o make && ./make > recomplauncher.json
#include "../launcher/setup.hpp"
#include "../src/port/settings.hpp"
#include "../src/window/pages.hpp"
#include <iostream>
#include <set>

namespace {
std::string quoted(const std::string& s) { std::string to = "\""; for (const char c : s) { if (c == '"' || c == '\\') to += '\\'; to += c; } return to + "\""; }
struct Row { ed::window::Standing where; std::string id, label, help; std::vector<std::pair<std::string, unsigned>> choices; long now, original; };
}

int main() {
    using namespace ed; Tuning tuning; ExtraSettings extra; auto settings = all_settings(tuning, extra);
    if (const auto wrong = read_rules_file("mods/battle-rules.txt", settings); !wrong.empty() || !std::filesystem::exists("mods/battle-rules.txt")) { std::cerr << "Start this in the project's folder. " << wrong << '\n'; return 1; }
    std::vector<Row> rows; const auto numbered = [](const std::vector<std::string>& names) { std::vector<std::pair<std::string, unsigned>> c; for (const auto& n : names) c.push_back({n, unsigned(c.size())}); return c; };
    const auto add = [&](const char* id, const char* section, std::string label, std::string help, std::vector<std::pair<std::string, unsigned>> choices, long now) { rows.push_back({window::standing(std::string("rule.") + id, section), id, std::move(label), std::move(help), std::move(choices), now, original_value(id).value_or(-1)}); };
    add("language", "System", "Language", "Your saves work in both", {{"English", 0}, {"Japanese", 1}}, 0);
    add("port_view", "Video", "Widescreen", "Battles, menus and films keep their own width", numbered(window::widescreen_choices), 0);
    add("fullscreen", "Video", "Fullscreen", "F11 changes it in the game", numbered({"Off", "On"}), 0);
    add("shader", "Video", "Shader", "How the dots are drawn on your screen", numbered(window::shader_choices), 1);
    rows[1].id = "widescreen"; rows[1].original = 0; rows[3].original = 0;
    static const std::set<std::string_view> only_in_the_game{"compare_looks", "show_boxes", "debug_menu", "original_code", "random_seed", "random_items", "random_shops", "random_enemies"};
    for (const auto& s : settings) if (!s.choices.empty() && !only_in_the_game.contains(s.name)) add(s.name, s.section, s.label, s.help, s.choices, *s.value);
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return std::pair(a.where.tab, a.where.order) < std::pair(b.where.tab, b.where.order); });

    std::cout << R"x({
  "$schema": "https://recomplauncher.com/schema/recomplauncher.json",
  "format": 1,
  "name": "Emerald Horn",
  "inputs": [
    {
      "id": "game",
      "label": "Your disc of Emerald Dragon (Japan) (Rev 1): the .cue file with its .bin files beside it, or one large .bin",
      "role": "game",
      "formats": [{ "type": "file", "extensions": ["cue", "bin", "img"] }]
    },
    {
      "id": "patch",
      "label": "The free English translation (.xdelta)",
      "help": "Version 1.0 by Stargood Translations. Download it at )x" << setup::PATCH_PAGE << R"x( and extract the zip. The right file is )x" << setup::PATCH_NAME << R"x( in the folder )x" << setup::PATCH_FOLDER << R"x(.",
      "role": "update",
      "formats": [{ "type": "file", "extensions": ["xdelta"] }],
      "sha256": ")x" << setup::PATCH_SHA << R"x("
    }
  ],
  "prepare": {
    "program": ["EmeraldDragon.exe", "EmeraldHorn-x86_64.AppImage"],
    "args": ["--prepare", "--game={input:game}", "--patch={input:patch}"],
    "label": "The game from your disc, with the translation",
    "done": ["{data}/ed_en.cue"],
    "keeps_copy": true
  },
  "start": {
    "program": ["EmeraldDragon.exe", "EmeraldHorn-x86_64.AppImage"],
    "args": ["--play"],
    "opens": "game"
  },
  "saves": [
    "{data}/save.bram",
    "{data}/quicksave",
    "{data}/play-stats.txt",
    "{install}/mods/menu-choices.txt",
    "{install}/mods/field-guide.txt",
    "{install}/mods/map-atlas.txt",
    "{install}/mods/map-notes.txt",
    "{install}/mods/songs-heard.txt",
    "{install}/mods/films-seen.txt",
    "{install}/mods/conversation-log.txt"
  ],
  "folders": {
    "game": [{ "path": "{data}" }],
    "logs": [{ "path": "{data}" }],
    "mods": [{ "path": "{install}/mods" }],
    "screenshots": [{ "path": "{data}/screenshots" }]
  },
  "actions": [
    { "id": "mods", "label": "Open Mods Folder", "open": "mods" },
    { "id": "screenshots", "label": "Open Screenshots", "open": "screenshots" }
  ],
  "config": [{ "id": "main", "format": "toml", "file": [{ "path": "{install}/mods/menu-choices.txt" }] }],
  "groups": [{ "id": "Battle", "advanced": true }, { "id": "Extras", "advanced": true }],
  "settings": [)x";
    bool first = true;
    for (const auto& r : rows) {
        std::string help = r.help; const auto name = [&](long v) { for (const auto& [n, value] : r.choices) if (long(value) == v) return n; return std::string(); };
        if (const auto original = name(r.original); !original.empty()) help += std::string(help.empty() || help.ends_with('.') ? help.empty() ? "" : " " : ". ") + "The original: " + original;
        std::cout << (first ? "\n" : ",\n") << "    {\n      \"id\": " << quoted(r.id) << ", \"label\": " << quoted(r.label) << ", \"group\": " << quoted(window::tab_names[std::size_t(r.where.tab)]) << ",\n";
        if (!help.empty()) std::cout << "      \"help\": " << quoted(help) << ",\n";
        std::cout << "      \"choices\": ["; for (std::size_t i = 0; i < r.choices.size(); ++i) std::cout << (i ? ",\n        " : "\n        ") << "{ \"label\": " << quoted(r.choices[i].first) << ", \"set\": { " << quoted(r.id) << ": \"" << r.choices[i].second << "\" } }";
        std::cout << "\n      ],\n      \"defaults\": { " << quoted(r.id) << ": \"" << r.now << "\" }\n    }"; first = false;
    }
    std::cout << "\n  ]\n}\n";
}
