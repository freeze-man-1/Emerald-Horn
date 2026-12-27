// Every setting a player can change: what it is called in the files, what it is
// called in the in-game menu, and which values the menu offers.
#pragma once
#include "../rules/look.hpp"
#include "../rules/pixel_styles.hpp"
#include "../rules/translation.hpp"
#include "../rules/turns.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ed {

struct Setting {
    const char* name; unsigned* value; long low, high;
    const char *section, *label, *help;                              // for the menu
    std::vector<std::pair<std::string, unsigned>> choices;
};

inline bool speech_cut = false;                                       // the player ended the line being spoken, so its text comes at once

// Settings that are not about the rules of the game.
struct ExtraSettings { unsigned sort_bags = 0, after_ending = 0, shared_bag = 0, debug_menu = 0, disc_speed = 1, music_volume = 100, voice_volume = 100, effects_volume = 100, show_fps = 0, show_boxes = 0, battle_speed = 1, enemy_hp = 0, internal_resolution = 1, pixel_style = unsigned(PixelStyle::smooth_edges), fill_sides = 0,
    resume = 0, rewind = 1, shop_compare = 2, instant_text = 0, skip_voices = 1, always_run = 0,
    less_flashing = 0, colour_filter = 0, colours = 0, play_timer = 0, guide_map = 0, explain = 1, sharp_letters = 0,
    smooth_motion = 0, filter_strength = 100, compare_looks = 1,
    mouse = 1, vsync = 1, drawing = 0, pause_away = 1,
    talk_log = 1, story_so_far = 2, goal_help = 2, live_map = 2, map_look = 0, map_chests = 1, map_corner = 0, map_size = 1, map_notes = 1,
    after_song = 1, only_favourites = 0, jukebox_along = 0,           // the jukebox
    original_code = 1, language = 0; };

// For the parts of the port that have no way to LiveRules, which sets it.
inline const ExtraSettings* chosen_extras = nullptr;
inline ExtraSettings extras() { return chosen_extras ? *chosen_extras : ExtraSettings{}; }

inline std::vector<Setting> all_settings(Tuning& tuning, ExtraSettings& extra) {
    using Choices = std::vector<std::pair<std::string, unsigned>>;
    const auto percent = [](std::initializer_list<unsigned> list) { Choices c; for (const auto v : list) c.push_back({std::to_string(v) + "%", v}); return c; };
    const auto damage = percent({0, 25, 50, 75, 100, 125, 150, 200, 300, 500}), strength = percent({25, 50, 75, 100, 125, 150, 200, 300}), reward = percent({0, 50, 100, 150, 200, 300, 500, 1000});
    const Choices off_on{{"Off", 0}, {"On", 1}};
    Choices seeds{{"Off", 0}}; for (unsigned i = 1; i <= 50; ++i) seeds.push_back({std::to_string(i), i});
    const auto volume = percent({0, 10, 25, 50, 75, 100, 125, 150, 200});
    return {
        {"internal_resolution", &extra.internal_resolution, 1, 4, "Video", "Internal resolution", "Ground and figures are drawn in this many times the dots", {{"Original", 1}, {"2x", 2}, {"3x", 3}, {"4x", 4}}},
        {"pixel_style", &extra.pixel_style, 0, unsigned(PixelStyle::count) - 1, "Video", "Pixel style", "From an internal resolution of 2x on", {{"Sharp squares", 0}, {"Clean lines", 1}, {"Smooth edges", 2}, {"Rounded", 3}, {"Painted", 4}, {"Long slopes", 5}}},
        {"sharp_letters", &extra.sharp_letters, 0, 1, "Video", "Letters", "Outlines stay clean at any size", {{"Original", 0}, {"Smooth outlines", 1}}},
        {"vsync", &extra.vsync, 0, 1, "Video", "Wait for the screen", "No picture is torn in two while you run", off_on},
        {"drawing", &extra.drawing, 0, 2, "Video", "Drawn with", "If the picture jumps while you run, try the others. Shaders need Automatic", {{"Automatic", 0}, {"Direct3D", 1}, {"OpenGL", 2}}},
        {"pause_away", &extra.pause_away, 0, 1, "Game", "Pause in the background", "While another window is in use, the game waits in silence", off_on},
        {"smooth_motion", &extra.smooth_motion, 0, 1, "Video", "Smooth motion", "On screens faster than 60 Hz, while walking about", off_on},
        {"filter_strength", &extra.filter_strength, 0, 300, "Video", "Shader strength", "Of lines, masks and grids", percent({25, 50, 75, 100, 150, 200, 300})},
        {"fill_sides", &extra.fill_sides, 0, 1, "Video", "Light up the sides", "With widescreen, in battles, menus and films", off_on},
        {"colours", &extra.colours, 0, last_look_number, "Video", "Colours", "Mods can add more: see mods/README.txt", {{"Original", original_colours}, {"Warm", warm}, {"Cool", cool}, {"Vivid", vivid}, {"Soft", soft}}},
        {"colour_filter", &extra.colour_filter, 0, 3, "Video", "Colour-blind help", "Shifts colours that are hard to tell apart", {{"Off", 0}, {"Red-weak", 1}, {"Green-weak", 2}, {"Blue-weak", 3}}},
        {"less_flashing", &extra.less_flashing, 0, 1, "Video", "Less flashing", "Softer full-screen flashes, not none", off_on},
        {"play_timer", &extra.play_timer, 0, 1, "Video", "Show play time", "The game's own clock, in a corner", off_on},
        {"show_fps", &extra.show_fps, 0, 1, "Video", "Show FPS", "Pictures shown per second, in a corner", off_on},
        {"show_boxes", &extra.show_boxes, 0, 1, "Video", "Show collision boxes", "Red: walls, green: you, blue: others", off_on},
        {"compare_looks", &extra.compare_looks, 0, 1, "Video", "Before and after", "While you change the look: the old one at the left, the new one at the right", off_on},
        {"music_volume", &extra.music_volume, 0, 200, "Sound", "Music", "The music on the disc", volume},
        {"voice_volume", &extra.voice_volume, 0, 200, "Sound", "Voices", "", volume},
        {"effects_volume", &extra.effects_volume, 0, 200, "Sound", "Sound effects", "And the music made by the sound chip", volume},
        {"walk_speed_percent", &tuning.walking.walk_speed_percent, 25, 400, "Game", "Walking speed", "Holding button I doubles it", percent({50, 75, 100, 125, 150, 200, 300})},
        {"encounter_percent", &tuning.walking.encounter_percent, 0, 1000, "Game", "Random battles", "How often they happen", {{"None", 0}, {"25%", 25}, {"50%", 50}, {"75%", 75}, {"100%", 100}, {"150%", 150}, {"200%", 200}}},
        {"skip_weak_encounters", &tuning.walking.skip_weak_encounters, 0, 1, "Game", "Skip weak battles", "The original skips them, so On", off_on},
        {"disc_speed", &extra.disc_speed, 1, 16, "Game", "Loading", "How fast the disc is read. Films stay as they were", {{"Original", 1}, {"2x", 2}, {"4x", 4}, {"8x", 8}}},
        {"always_run", &extra.always_run, 0, 1, "Game", "Always run", "Holding button I walks instead", off_on},
        {"original_code", &extra.original_code, 0, 2, "Game", "Original code", "Allow it, report where it runs, or stop there", {{"Allow", 0}, {"Report", 1}, {"Stop", 2}}},
        {"instant_text", &extra.instant_text, 0, 1, "Game", "Instant text", "Speech keeps its own pace", off_on},
        {"skip_voices", &extra.skip_voices, 0, 1, "Game", "Skip voiced lines", "Button I ends a spoken line and goes on", off_on},
        {"shop_compare", &extra.shop_compare, 0, 2, "Game", "Shops and equipment", "How many you have, what it does, stats now and then", {{"Original", 0}, {"Small, in shops", 1}, {"Full comparison", 2}}},
        {"explain", &extra.explain, 0, 1, "Game", "Explain items and magic", "Beside the lists, and on the Status page", off_on},
        {"story_so_far", &extra.story_so_far, 0, 3, "Game", "The story so far", "A reminder of what has happened, on the page Play. It can also show up by itself when you load a save", {{"Off", 0}, {"In the menu", 1}, {"After a day away", 2}, {"After loading", 3}}},
        {"mouse", &extra.mouse, 0, 1, "Game", "Mouse", "Hold to walk, click to choose, right: back", off_on},
        {"talk_log", &extra.talk_log, 0, 1, "Game", "Conversation log", "What people said, to read again: L, or Y on a gamepad. Changes nothing in the game", off_on},
        {"shared_bag", &extra.shared_bag, 0, 1, "Game", "One bag for everybody", "Equal things stack; storage is part of it", off_on},
        {"sort_bags", &extra.sort_bags, 0, 1, "Game", "Keep bags sorted", "Sorted whenever the main menu opens", off_on},
        {"after_ending", &extra.after_ending, 0, 1, "Game", "After the ending", "The last picture stays, or button I leads to the list of saves with New game", {{"Stay there", 0}, {"New game or load", 1}}},
        {"resume", &extra.resume, 0, 1, "Game", "Resume where you quit", "Skips the title. Separate from saving", off_on},
        {"rewind", &extra.rewind, 0, 1, "Game", "Rewind", "Hold Backspace, or Back + left trigger", off_on},
        {"live_map", &extra.live_map, 0, 3, "Game", "Map while walking", "The map button: M, or press the left stick", {{"Off", 0}, {"In the corner", 1}, {"See-through, hold", 2}, {"Both", 3}}},
        {"goal_help", &extra.goal_help, 0, 3, "Game", "Next goal", "On the maps. The way is drawn as dots up to a star", {{"Off", 0}, {"The game's own hint", 1}, {"Name of the place", 2}, {"Name and the way", 3}}},
        {"map_look", &extra.map_look, 0, 1, "Game", "Corner map drawn as", "Lines, or the place itself made small", {{"Lines", 0}, {"The place itself", 1}}},
        {"map_chests", &extra.map_chests, 0, 2, "Game", "Chests on the map", "Golden: closed. Grey with an open lid: opened", {{"Off", 0}, {"The ones you saw", 1}, {"All", 2}}},
        {"map_corner", &extra.map_corner, 0, 3, "Game", "Corner", "Where the small map stands", {{"Upper right", 0}, {"Upper left", 1}, {"Lower right", 2}, {"Lower left", 3}}},
        {"map_size", &extra.map_size, 0, 2, "Game", "Size of the small map", "", {{"Small", 0}, {"Medium", 1}, {"Large", 2}}},
        {"map_notes", &extra.map_notes, 0, 1, "Game", "Your own notes", "Put one with B, or X on a gamepad. The atlas shows them all", {{"Only in the atlas", 0}, {"On every map", 1}}},
        {"guide_map", &extra.guide_map, 0, 1, "Game", "Maps show", "The field guide, too, and what is in the chests", {{"What you saw", 0}, {"Everything", 1}}},
        {"debug_menu", &extra.debug_menu, 0, 1, "Game", "Developers' menu", "Hold Run, press Select while walking", off_on},
        {"battle_speed", &extra.battle_speed, 1, 4, "Battle", "Battle speed", "The music and your own decisions keep their pace", {{"Original", 1}, {"2x", 2}, {"3x", 3}, {"4x", 4}}},
        {"control_allies", &tuning.turns.control_allies, 0, 1, "Battle", "Move your allies yourself", "One by one: Control, on the Party menu or in battle", off_on},
        {"dragon_attacks", &tuning.turns.dragon_attacks, 0, 2, "Battle", "Dragon attacks", "As on the SNES: Atrushan's \"Dragon\" in battle, with the dragons' keepsakes", {{"Off", 0}, {"The ones you own", 1}, {"All, to try them", 2}}},
        {"enemy_hp", &extra.enemy_hp, 0, 3, "Battle", "Show enemy HP", "Under every enemy", {{"Off", 0}, {"Bars", 1}, {"Numbers", 2}, {"Both", 3}}},
        {"party_damage_percent", &tuning.battle.party_damage_percent, 0, 10000, "Battle", "Your damage", "", damage},
        {"party_magic_damage_percent", &tuning.actions.party_magic_damage_percent, 0, 10000, "Battle", "Your magic", "Also techniques and items", damage},
        {"party_action_points_percent", &tuning.turns.party_action_points_percent, 1, 1000, "Battle", "Your action points", "Steps and attacks each turn", percent({50, 75, 100, 150, 200, 300})},
        {"party_initiative_bonus", &tuning.turns.party_initiative_bonus, 0, 255, "Battle", "You always go first", "", {{"Off", 0}, {"On", 255}}},
        {"enemy_damage_percent", &tuning.battle.enemy_damage_percent, 0, 10000, "Battle", "Enemy damage", "", damage},
        {"enemy_magic_damage_percent", &tuning.actions.enemy_magic_damage_percent, 0, 10000, "Battle", "Enemy magic", "", damage},
        {"enemy_action_points_percent", &tuning.turns.enemy_action_points_percent, 1, 1000, "Battle", "Enemy action points", "", percent({50, 75, 100, 150, 200})},
        {"enemy_hp_percent", &tuning.enemies.hp_percent, 1, 10000, "Battle", "Enemy HP", "From the next battle on", strength},
        {"enemy_attack_percent", &tuning.enemies.attack_percent, 0, 10000, "Battle", "Enemy attack", "From the next battle on", strength},
        {"enemy_defense_percent", &tuning.enemies.defense_percent, 0, 10000, "Battle", "Enemy defense", "From the next battle on", strength},
        {"most_enemies", &tuning.enemies.most_enemies, 1, 8, "Battle", "Most enemies", "In a random battle", {{"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}, {"5", 5}, {"6", 6}, {"7", 7}, {"8", 8}}},
        {"hit_bonus", &tuning.battle.hit_bonus, 0, 1000, "Battle", "Attacks hit", "Yours and theirs", {{"Less", 120}, {"Original", 160}, {"More", 200}, {"Always", 1000}}},
        {"escape_bonus", &tuning.actions.escape_bonus, 0, 25, "Battle", "Running away", "", {{"Original", 0}, {"Easier", 8}, {"Always works", 25}}},
        {"exp_percent", &tuning.party.exp_percent, 0, 10000, "Rewards", "EXP", "", reward},
        {"allies_grow", &tuning.party.allies_grow, 0, 1, "Rewards", "Allies get stronger too", "Once Atrushan has passed their level", off_on},
        {"gold_percent", &tuning.party.gold_percent, 0, 10000, "Rewards", "Pulse", "The game's money", reward},
        {"level_gain_bonus", &tuning.party.level_gain_bonus, 0, 50, "Rewards", "Extra gain per level", "Added to every stat", {{"None", 0}, {"+1", 1}, {"+2", 2}, {"+3", 3}, {"+5", 5}}},
        {"random_seed", &tuning.random.seed, 0, 999999999, "Randomizer", "Seed", "Each number is another game. Best from a new start", seeds},
        {"random_items", &tuning.random.items, 0, 1, "Randomizer", "Chests and gifts", "Other things of about the same worth", off_on},
        {"random_shops", &tuning.random.shops, 0, 1, "Randomizer", "Shops", "Other goods. Key items never change", off_on},
        {"random_enemies", &tuning.random.enemies, 0, 1, "Randomizer", "Enemies", "Up to a third stronger or weaker", off_on},
        {"fix_confuse_spell", &tuning.actions.fix_confuse_spell, 0, 1, "Original mistakes", "Fix confusion spell", "It works when it should fail", off_on},
        {"fix_bow_beam", &tuning.actions.fix_bow_beam, 0, 1, "Original mistakes", "Fix piercing arrow", "It was meant to widen as it flies", off_on},
        // Only in the files; the menu has a page of its own for the language.
        {"language", &extra.language, 0, translation::last_number, "", "", "", {}},
        // And the jukebox has them on its page.
        {"after_song", &extra.after_song, 0, 4, "", "", "", {}}, {"only_favourites", &extra.only_favourites, 0, 1, "", "", "", {}}, {"jukebox_along", &extra.jukebox_along, 0, 1, "", "", "", {}},
        {"critical_start", &tuning.battle.critical_start, 0, 255, "", "", "", {}},
        {"hit_roll", &tuning.battle.hit_roll, 1, 255, "", "", "", {}},
    };
}

// What each setting is in the original game, for the mark in the menu and in the launcher.
// Those that belong to something the port has added have no such value: they stand in the second list.
inline std::optional<long> original_value(std::string_view name) {
    static constexpr std::pair<std::string_view, long> values[] = {
        {"internal_resolution", 1}, {"pixel_style", 0}, {"sharp_letters", 0}, {"smooth_motion", 0}, {"fill_sides", 0}, {"colours", original_colours}, {"colour_filter", 0}, {"less_flashing", 0},
        {"play_timer", 0}, {"show_fps", 0}, {"show_boxes", 0}, {"music_volume", 100}, {"voice_volume", 100}, {"effects_volume", 100},
        {"walk_speed_percent", 100}, {"encounter_percent", 100}, {"skip_weak_encounters", 1}, {"disc_speed", 1}, {"always_run", 0}, {"instant_text", 0}, {"skip_voices", 0},
        {"shop_compare", 0}, {"explain", 0}, {"mouse", 0}, {"shared_bag", 0}, {"sort_bags", 0}, {"resume", 0}, {"after_ending", 0}, {"rewind", 0}, {"live_map", 0}, {"goal_help", 0}, {"story_so_far", 0}, {"debug_menu", 0}, {"talk_log", 0},
        {"battle_speed", 1}, {"control_allies", 0}, {"dragon_attacks", 0}, {"enemy_hp", 0}, {"party_damage_percent", 100}, {"party_magic_damage_percent", 100}, {"party_action_points_percent", 100}, {"party_initiative_bonus", 0},
        {"enemy_damage_percent", 100}, {"enemy_magic_damage_percent", 100}, {"enemy_action_points_percent", 100}, {"enemy_hp_percent", 100}, {"enemy_attack_percent", 100}, {"enemy_defense_percent", 100},
        {"most_enemies", 8}, {"hit_bonus", 160}, {"escape_bonus", 0}, {"exp_percent", 100}, {"allies_grow", 0}, {"gold_percent", 100}, {"level_gain_bonus", 0},
        {"random_seed", 0}, {"fix_confuse_spell", 0}, {"fix_bow_beam", 0},
        {"widescreen", 0}, {"shader", 0},                            // the window's own; see pages.hpp for their names
    };
    for (const auto& [known, value] : values) if (known == name) return value;
    return std::nullopt;
}
inline constexpr std::string_view without_original[] = {"vsync", "drawing", "pause_away", "filter_strength", "compare_looks", "original_code", "map_look", "map_chests", "map_corner", "map_size", "map_notes", "guide_map", "after_song", "only_favourites", "jukebox_along",
    "random_items", "random_shops", "random_enemies"};          // which parts a seed mixes up; without one they do nothing

// Those that a comparison of before and after is for. What can only be seen while something moves isn't among them.
inline bool changes_the_look(std::string_view name) {
    for (const std::string_view one : {"shader", "filter_strength", "fill_sides", "internal_resolution", "pixel_style", "sharp_letters", "colours", "colour_filter"}) if (one == name) return true;
    return false;
}

// "Recommended extras": comfort and a clearer picture for somebody who plays for the first time.
// Nothing here makes fights easier. `or_more`: a player who has chosen more keeps it.
struct Recommended { const char* name; unsigned value; bool or_more = false; };
inline constexpr Recommended recommended_extras[] = {
    {"sharp_letters", 1}, {"internal_resolution", 3, true}, {"pixel_style", unsigned(PixelStyle::smooth_edges)}, {"smooth_motion", 1},
    {"always_run", 1}, {"disc_speed", 4, true}, {"skip_voices", 1}, {"explain", 1}, {"shop_compare", 2}, {"live_map", 3}, {"goal_help", 2, true}, {"map_chests", 1, true}, {"mouse", 1}, {"rewind", 1}, {"talk_log", 1},
};
// Does a setting have to change for that?
inline bool still_to_do(const Recommended& r, long now) { return r.or_more ? now < long(r.value) : now != long(r.value); }

// "Smooth picture" of the builds up to 27 became two settings. Old files keep their meaning.
template <class Set> bool from_older_builds(const std::string& name, long value, const Set& set) {
    if (name != "smooth_picture") return false;
    set("internal_resolution", std::clamp(value, 1L, 4L)); if (value > 1) set("pixel_style", long(PixelStyle::smooth_edges));
    return true;
}

// Lines of `name = value`; # starts a comment. Returns what is wrong, or "".
inline std::string read_rules_file(const std::filesystem::path& path, const std::vector<Setting>& settings) {
    std::ifstream file(path); std::string line;
    for (int number = 1; std::getline(file, line); ++number) {
        line = line.substr(0, line.find('#'));
        std::replace(line.begin(), line.end(), '=', ' ');
        std::istringstream text(line); std::string name, extra; long value = 0;
        if (!(text >> name)) continue;
        if (name == "smooth_picture" && text >> value && value >= 0 && value <= 4 && !(text >> extra)) {
            from_older_builds(name, value, [&](const char* now, long v) { for (const auto& s : settings) if (std::string_view(s.name) == now) *s.value = unsigned(v); }); continue; }
        const auto setting = std::find_if(settings.begin(), settings.end(), [&](const auto& s) { return name == s.name; });
        if (setting == settings.end() || !(text >> value) || value < setting->low || value > setting->high || (text >> extra))
            return "rules file: problem on line " + std::to_string(number);
        *setting->value = unsigned(value);
    }
    return {};
}

// What the player chose in the menu, kept beside the other files.
// Also holds choices about the window, which the desktop program looks up.
class MenuChoices {
public:
    static constexpr const char* file_name = "menu-choices.txt";
    std::map<std::string, long> values;

    bool load(const std::filesystem::path& path) {
        path_ = path; values.clear();
        std::ifstream file(path); std::string line;
        while (std::getline(file, line)) {
            line = line.substr(0, line.find('#')); std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string name; long value;
            if (text >> name >> value) values[name] = value;
        }
        if (const auto old = values.find("smooth_picture"); old != values.end()) {
            const long value = old->second; values.erase(old); from_older_builds("smooth_picture", value, [&](const char* now, long v) { values.try_emplace(now, v); }); }
        return !values.empty();
    }
    // Written to a second file first, so that a crash can't leave half of it.
    bool set(const std::string& name, long value) {
        values[name] = value;
        if (path_.empty()) return false;
        auto fresh = path_; fresh += ".new";
        {
            std::ofstream file(fresh, std::ios::trunc);
            file << "# What you chose in the in-game menu (F1). These win over the other files.\n# Delete this file to forget them.\n";
            for (const auto& [key, number] : values) file << key << " = " << number << '\n';
            if (!file.flush()) return false;
        }
        std::error_code problem; std::filesystem::rename(fresh, path_, problem);
        return !problem;
    }
private:
    std::filesystem::path path_;
};

// A mod is a folder inside mods/. Which ones are on, in order, is in mods/enabled.txt.
class ModFolders {
public:
    struct Mod { std::string name; bool on; };
    std::vector<Mod> mods;                                           // those that are on first, in their order
    std::string problem;

    void load(const std::filesystem::path& root) {
        root_ = root; mods.clear();
        std::ifstream file(root / "enabled.txt"); std::string line;
        while (std::getline(file, line)) {
            line = line.substr(0, line.find('#'));
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
            line.erase(0, line.find_first_not_of(" \t") == std::string::npos ? line.size() : line.find_first_not_of(" \t"));
            if (line.empty()) continue;
            if (line.find_first_of("/\\:") != std::string::npos || line == ".." || !std::filesystem::is_directory(folder(line))) { problem = "mods/enabled.txt: there is no folder called " + line; return; }
            if (std::none_of(mods.begin(), mods.end(), [&](const Mod& m) { return m.name == line; })) mods.push_back({line, true});
        }
        std::vector<Mod> off; std::error_code none;
        for (const auto& entry : std::filesystem::directory_iterator(root, none)) if (entry.is_directory(none)) {
            const auto wide = entry.path().filename().u8string(); const std::string name(wide.begin(), wide.end());
            if (name == "game-scripts" || name == "film-pictures") continue;      // written by the game itself: its scripts, only to be read, and what the films page shows
            if (std::none_of(mods.begin(), mods.end(), [&](const Mod& m) { return m.name == name; })) off.push_back({name, false});
        }
        std::sort(off.begin(), off.end(), [](const Mod& a, const Mod& b) { return a.name < b.name; });
        mods.insert(mods.end(), off.begin(), off.end());
    }
    std::filesystem::path folder(const std::string& name) const { return root_ / std::filesystem::path(std::u8string(name.begin(), name.end())); }
    // Does it have more than scripts? Those files are only read when the game starts.
    static bool has_files(const std::filesystem::path& folder) {
        std::error_code none; for (const char* name : {"battle-rules.txt", "game-data.txt", "text.txt", "colours.txt", "music", "letters.ttf", "letters.otf"}) if (std::filesystem::exists(folder / name, none)) return true;
        return false;
    }
    // Which place it has among those that are on, counted from 1; 0 switches it off.
    void put(const std::string& name, int place) {
        const auto found = std::find_if(mods.begin(), mods.end(), [&](const Mod& m) { return m.name == name; }); if (found == mods.end()) return;
        mods.erase(found); const int on = int(std::count_if(mods.begin(), mods.end(), [](const Mod& m) { return m.on; }));
        mods.insert(mods.begin() + (place ? std::clamp(place - 1, 0, on) : on), Mod{name, place > 0}); set(name, place > 0);
    }
    void set(const std::string& name, bool on) {
        for (auto& mod : mods) if (mod.name == name) mod.on = on;
        std::ofstream file(root_ / "enabled.txt", std::ios::trunc);
        file << "# Mods that are switched on: names of folders in here, one per line.\n# Later ones win. The in-game menu (F1) changes this list too.\n";
        for (const auto& mod : mods) if (mod.on) file << mod.name << '\n';
    }
private:
    std::filesystem::path root_;
};

} // namespace ed
