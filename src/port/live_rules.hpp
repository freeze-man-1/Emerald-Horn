// Runs the C++ battle rules inside the live game.
//   original: the game's own (recompiled) code decides everything
//   native:   the C++ rules replace it, with optional tuning
//   verify:   the game's code decides, and the C++ answer is checked against it
#pragma once
#include <bitset>
#include <cstdlib>
#include <set>
#include "language_files.hpp"
#include "connecting_routines.hpp"
#include "connecting_menus.hpp"
#include "connecting_story.hpp"
#include "connecting_rest.hpp"
#include "connecting_start.hpp"
#include "japanese_routines.hpp"
#include "film_core_moved.hpp"
#include "film_scenes_moved.hpp"
#include "original_code.hpp"
#include "../window/menu_window.hpp"
#include "party_routines.hpp"
#include "walking_routines.hpp"
#include "save_routines.hpp"
#include "settings.hpp"
#include "../rules/statistics.hpp"
#include "../modding/js_mods.hpp"
#include "../rules/mod_hooks.hpp"
#include "own_music.hpp"
#include "music_routines.hpp"
#include "direction_routines.hpp"
#include "film_routines.hpp"
#include "data_folder.hpp"
#include "film_theater.hpp"
#include "after_ending.hpp"
#include "letter_routines.hpp"
#include "kernel_routines.hpp"
#include "menu_routines.hpp"
#include "shop_routines.hpp"
#include "save_list.hpp"
#include "fight_routines.hpp"
#include "fight_flow.hpp"
#include "area_loading.hpp"
#include "field_guide.hpp"
#include "dragon_show.hpp"
#include "party_change.hpp"
#include "glue_routines.hpp"
#include "live_check.hpp"
#include "mouse.hpp"
#include "story_memory.hpp"
#include "talk_log.hpp"
#include "turn_player.hpp"
#include "pce/runtime.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace ed {

class LiveRules {
public:
    enum class Mode { original, native, verify };
    Mode mode = Mode::original;
    Tuning tuning;
private:
    ExtraSettings extra_;
public:

    static std::optional<Mode> parse_mode(const std::string& name) {
        if (name == "original") return Mode::original;
        if (name == "native") return Mode::native;
        if (name == "verify") return Mode::verify;
        return std::nullopt;
    }
    std::vector<Setting> settings = all_settings(tuning, extra_);
    MenuChoices choices;
    ModFolders mods;
    modding::JsMods js;                                      // those of the mods that are written in JavaScript
    void load_js() {
        std::vector<modding::JsMods::Folder> on; for (const auto& mod : mods.mods) if (mod.on) on.push_back({mod.name, mods.folder(mod.name)});
        const auto now = [this] { return playing_ ? view(*playing_) : std::span<const std::uint8_t>(); };
        js.log = data_folder(folder_.parent_path()) / "mods-log.txt"; js.shared_bag = [this] { return extra_.shared_bag != 0; };
        js.item_name = [now](int n) { return now().empty() ? "" : story::listed_name(now(), 0x65C8, n); }; js.place_name = [now](int n) { return now().empty() ? "" : place_name(now(), n); };
        js.person_name = [now](int n, bool enemy) { return now().empty() ? "" : enemy ? name_of_enemy(now(), n) : story::listed_name(now(), 0x6AF6, n < 0x10 ? n : 0); };
        js.load(on);
        mod_hooks::change_damage = {}; mod_hooks::item_used = {}; if (!js.any_hooks()) return;       // then nobody is asked
        mod_hooks::change_damage = [this](int attacker, int target, int amount, bool magic) { return playing_ ? js.change_damage({playing_->bytes->data(), playing_->bytes->size()}, attacker, target, amount, magic) : amount; };
        mod_hooks::item_used = [this](int item, int slot) { js.item_used(item, slot); };
    }
    LiveRules() {
        companions.kept = &choices; companions.tuning = &tuning;
        glue::text_changes = &text_changes_; saves::tuning = &tuning; story::tuning = &tuning; chosen_extras = &extra_;
        talk.wanted = [this] { return extra_.talk_log && mode == Mode::native && !theater.on(); }; talk.place_name = [](TalkLog::Ram ram) { return film(ram) ? std::string() : place_name(ram); };
        guide.wording = &text_changes_; guide.data = &tuning.data; guide.place_name = [](FieldGuide::Ram ram) { return place_name(ram); };
    }
    ~LiveRules() { mod_hooks::change_damage = {}; mod_hooks::item_used = {}; }
    LiveRules(const LiveRules&) = delete;                    // settings point into this object
    // Films keep the original's speed: their speech runs along with the loading.
    unsigned disc_speed(const pce::Bus& bus) const { return extra_.disc_speed == 1 || film(bus) ? 1 : extra_.disc_speed; }
    static bool film(const pce::Bus& bus) { return film(view(bus)); }
    static bool film(std::span<const std::uint8_t> game) {
        static const auto& field = *std::find_if(std::begin(direction_table), std::end(direction_table), [](const Routine& r) { return std::string_view(r.name) == "sort figures"; });
        return !code_matches(field, game);
    }
    FieldGuide guide;
    TalkLog talk;                                            // what people said
    PartyChange companions;                                  // the "Party..." page
    Explanation explanation(const pce::Bus& bus) const { return explain::explanation(view(bus), tuning); }      // of what a menu's cursor is on
    void look_around(const pce::Bus& bus) { if (const auto now = bus.vdc.video.sequence(); now != looked_) { looked_ = now; if (!film(bus) && !theater.on()) guide.watch(view(bus), bus.vce.palette); } }
    const ExtraSettings& extra() const { return extra_; }
    ExtraSettings exchange(const ExtraSettings& other) { return std::exchange(extra_, other); }      // for a moment, to draw the same picture as it was
    OwnMusic music;
    std::vector<Look> looks;                                 // from colours.txt, besides the built-in ones
    const Look& look() const {
        for (const auto& l : looks) if (look_number(l.name) == extra_.colours) return l;
        return built_in_look(extra_.colours);
    }
    FilmTheater theater;                                     // films to see again
    Watcher watcher;
    Mouse mouse;
    // Once for every picture.
    void watch(const pce::Bus& bus) {
        if (mode == Mode::native && js.any_hooks()) { playing_ = &bus; js.watch({bus.bytes->data(), bus.bytes->size()}); }
        memory::allies_are_yours = tuning.turns.control_allies; memory::dragon_attacks = tuning.turns.dragon_attacks; if (tuning.turns.dragon_attacks) dragon::show.new_battle({bus.bytes->data(), bus.bytes->size()}); dragon::show.next_picture({bus.bytes->data(), bus.bytes->size()});
        if (bus.vdc.video.sequence() % 64 == 0) companions.watch(view(bus));
        const auto game = view(bus); const auto work = [&](int at) { return int(game[memory::work(std::uint32_t(at))]); }; const auto of = [&](int column, int who) { return int(game[memory::stats(std::uint32_t(column + who))]); };
        Glance g; g.minutes = work(0x2635) | work(0x2636) << 8; g.playing = g.minutes != 0xFFFF; g.fighting = work(0x2083) & 1; g.outcome = g.fighting ? work(0x35B6) : 0;
        g.area = work(0x263A) << 8 | work(0x263B); g.x = work(0x2068) | work(0x2069) << 8; g.y = work(0x206A) | work(0x206B) << 8;
        g.gold = std::uint32_t(of(0xE7AE, 0) | of(0xE7AF, 0) << 8 | of(0xE7B0, 0) << 16); g.saves = saves::games_saved;
        for (int i = 0; i < 8; ++i) { const int type = of(0xE80A, party_slots + i); g.enemies[std::size_t(i)] = type && type != 0x7F; g.down[std::size_t(i)] = of(0xE95C, party_slots + i) & 0x80; }
        watcher.look(g); talk.watch(game);
    }

    // Reads the folder's own files, then every mod that is on, then what the
    // player chose in the menu. Returns an error message or "".
    std::string load(const std::filesystem::path& path) {
        if (!std::ifstream(path)) return "cannot open rules file";
        const auto folder = path.parent_path(); folder_ = folder;
        if (auto problem = load_folder(folder, path); !problem.empty()) return problem;
        mods.load(folder);
        if (!mods.problem.empty()) return mods.problem;
        for (const auto& mod : mods.mods) if (mod.on)
            if (auto problem = load_folder(mods.folder(mod.name), mods.folder(mod.name) / "battle-rules.txt"); !problem.empty()) return "mod " + mod.name + ", " + problem;
        for (auto& setting : settings) if (std::string_view(setting.name) == "colours") for (const auto& l : looks) setting.choices.push_back({l.name, look_number(l.name)});
        choices.load(folder / MenuChoices::file_name); guide.load(folder / FieldGuide::file_name); theater.load(folder); talk.load(folder / TalkLog::file_name);
        for (const auto& setting : settings) if (const auto found = choices.values.find(setting.name); found != choices.values.end())
            *setting.value = unsigned(std::clamp(found->second, setting.low, setting.high));
        load_js(); return {};
    }
    // A font for "Letters: smooth outlines" and the menus: of the last mod that is on, or in mods/ itself.
    std::filesystem::path own_letters() const {
        std::filesystem::path found; std::error_code none; if (folder_.empty()) return found;
        const auto look = [&](const std::filesystem::path& in) { for (const char* name : {"letters.ttf", "letters.otf"}) if (std::filesystem::is_regular_file(in / name, none)) found = in / name; };
        look(folder_); for (const auto& mod : mods.mods) if (mod.on) look(mods.folder(mod.name));
        return found;
    }
    // Languages that somebody has added lie next to the mods. Any of them can be chosen while the game runs; only Japanese is another disc.
    const std::filesystem::path& folder() const { return folder_; }
    std::filesystem::path languages() const { return folder_.parent_path() / "languages"; }
    void speak() { language::use(languages(), extra_.language); window::in_other_words = &language::say;
        // For translators and for testing: a list of what was told in English.
        if (const char* list = std::getenv("ED_UNTRANSLATED")) story::untranslated = [file = std::string(list), seen = std::set<std::string>()](const std::string& text) mutable { if (seen.insert(text).second) std::ofstream(file, std::ios::app) << translation::write_po({"", text, "", {}, 0, false}); };
    }
    std::string load_folder(const std::filesystem::path& folder, const std::filesystem::path& rules) {
        for (const auto& problem : {read_rules_file(rules, settings), load_data(folder / "game-data.txt"), load_text(folder / "text.txt"), load_looks(folder / "colours.txt"), music.add(folder)}) if (!problem.empty()) return problem;
        return {};
    }
    std::string load_looks(const std::filesystem::path& path) { std::ifstream file(path); return read_looks(file, looks); }
    // From the menu: used at once and remembered.
    void choose(const std::string& name, long value) {
        for (const auto& setting : settings) if (name == setting.name) *setting.value = unsigned(value);
        choices.set(name, value);
    }

    // Lines like `Killer Snake => Garden Snake`. The file is optional.
    std::string load_text(const std::filesystem::path& path) {
        std::ifstream file(path); std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            if (!text_changes_.add(line)) return "text file: problem on line " + std::to_string(number);
        }
        return {};
    }

    // Lines like `enemy 0x70 hp=200 exp=5`, for items, enemies and battle actions.
    std::string load_data(const std::filesystem::path& path) {
        std::ifstream file(path);
        using D = DataChange;
        struct Name { const char* name; D::Field field; long low, high; };
        static constexpr Name item_fields[] = {{"price", D::price, 0, 65535}, {"attack", D::attack, 0, 999}, {"defense", D::defense, 0, 999}, {"intelligence", D::intelligence, -128, 127},
            {"agility", D::agility, -128, 127}, {"action_points", D::action_points, -128, 127}, {"attack_cost", D::attack_cost, 1, 255}, {"range", D::range, 1, 20}};
        static constexpr Name enemy_fields[] = {{"hp", D::hp, 1, 65535}, {"attack", D::attack, 0, 65535}, {"defense", D::defense, 0, 65535}, {"intelligence", D::intelligence, 0, 255},
            {"agility", D::agility, 0, 255}, {"action_points", D::action_points, 0, 255}, {"exp", D::exp, 0, 65535}, {"gold", D::gold, 0, 65535}, {"habits", D::habits, 0, 63}};
        static constexpr Name action_fields[] = {{"cost", D::cost, 0, 255}, {"amount", D::amount, 0, 65535}};
        std::string line;
        for (int number = 1; std::getline(file, line); ++number) {
            const auto wrong = [&] { return "game data file: problem on line " + std::to_string(number); };
            line = line.substr(0, line.find('#'));
            std::replace(line.begin(), line.end(), '=', ' ');
            std::istringstream text(line); std::string kind, word, name;
            if (!(text >> kind)) continue;
            std::span<const Name> names; D change{};
            if (kind == "item") { change.kind = D::item; names = item_fields; }
            else if (kind == "enemy") { change.kind = D::enemy; names = enemy_fields; }
            else if (kind == "action") { change.kind = D::action; names = action_fields; }
            else return wrong();
            const auto parse = [&](long& out) { char* end = nullptr; if (!(text >> word)) return false; out = std::strtol(word.c_str(), &end, 0); return !*end; };
            long id = 0;
            if (!parse(id) || id < 1 || id > (change.kind == D::item ? item_count - 1 : change.kind == D::action ? action_count - 1 : 0x7E)) {
                if (!(change.kind == D::enemy && id > 0x7F && id < 256)) return wrong();
            }
            change.number = int(id);
            while (text >> name) {
                const auto field = std::find_if(names.begin(), names.end(), [&](const auto& n) { return name == n.name; });
                if (field == names.end() || !parse(change.value) || change.value < field->low || change.value > field->high) return wrong();
                change.field = field->field;
                tuning.data.push_back(change);
            }
        }
        return {};
    }

    // Runs everything that is C++ from here on, one piece after the other, until
    // the original has to do something itself. Now and then the host gets a turn.
    // Returns whether it could go on at once: then the original has nothing to do here.
    bool before_instruction(pce::Bus& bus, pce::Cpu& cpu) {
        if (mode != Mode::native) { one_piece(bus, cpu); return false; }
        kernel::battle_speed = int(extra_.battle_speed);
        const auto start = cpu.ticks, frame = bus.vdc.video.sequence(); ours_before_ = false;
        for (int i = 0; i < 1000 || work_time_.waiting(cpu); ++i) {
            const auto pc = cpu.pc; const auto sp = cpu.sp; const auto ticks = cpu.ticks; aside_ = nullptr;
            if (!one_piece(bus, cpu) && cpu.pc == pc && cpu.sp == sp && cpu.ticks == ticks) {
                const auto wish = static_cast<OriginalCode::Wish>(std::min(extra_.original_code, 2u));
                original.step(bus, cpu, ours_before_, wish);
                const auto fresh = original.news();
                if (wish == OriginalCode::Wish::stop && original.take_entry()) {
                    stopped_at_ = original.current();
                    stop_requested_ = true;
                }
                if (wish != OriginalCode::Wish::allow && fresh) {
                    const auto path = folder_.empty() ? std::filesystem::path("data/original-code.txt") : data_folder(folder_.parent_path()) / "original-code.txt";
                    const auto line = OriginalCode::line(*fresh) + (aside_ ? std::string("  C++ stepped aside: ") + aside_ : std::string());      // or there is none for this place
                    if (!told_read_) { told_read_ = true; std::ifstream in(path);
                        for (std::string old; std::getline(in, old);) if (old.starts_with("build ")) { told_.clear(); headed_ = old.starts_with(OriginalCode::build); } else told_.insert(old.substr(0, 31));
                        if (!headed_) told_.clear();                             // what older builds met may be C++ by now
                    }
                    if (told_.insert(line.substr(0, 31)).second) {                       // each place once per build, however often one plays
                        std::error_code error; if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path(), error);
                        std::ofstream out(path, std::ios::app); if (out) { if (!headed_) out << OriginalCode::build << '\n'; headed_ = true; out << line << '\n'; }
                    }
                    if (const auto picture = bus.vdc.video.sequence(); !note_at_ || picture > note_at_ + 900) { note_at_ = picture; notice_ = line; }     // not one after another during films
                }
                return false;
            }
            ours_before_ = true; bus.begin_instruction(cpu); bus.service_interrupt(cpu);
            const bool time_for_host = cpu.ticks - start > 20000 || bus.vdc.video.sequence() != frame;
            if (time_for_host && !work_time_.waiting(cpu) && (cpu.pc == kernel::waiting || cpu.pc == kernel::film_waiting || cpu.ticks - start > 200000)) break;    // best while the game waits: there the original's next instruction is no loss
        }
        return true;
    }
    OriginalCode original;                                          // what C++ doesn't do
    const char* aside_ = nullptr;                                   // the routine that could have, but didn't, at this instruction
    bool stop_requested() const { return stop_requested_; }
    std::string take_original_code_notice() { return std::exchange(notice_, {}); }
    const std::optional<OriginalCode::Stretch>& stopped_at() const { return stopped_at_; }
    // True if C++ has done something in the place of the original.
    bool one_piece(pce::Bus& bus, pce::Cpu& cpu) {
        if (mode == Mode::original) return theater.look(bus, cpu);
        after_ending_.look(bus, extra_.after_ending && !theater.on());
        if (work_time_.pay(bus, cpu)) return true;
        const bool waited = theater.phase == FilmTheater::Phase::waiting; if (theater.look(bus, cpu)) return true;
        if (waited && theater.shows()) work_time_.clear();             // the game has been left where it was
        while (!pending_.empty() && cpu.pc == pending_.back().return_pc && cpu.sp == pending_.back().return_sp) finish_check(bus, cpu);
        if (mode == Mode::verify) turns_.verify(bus, cpu);
        if (mode == Mode::native && turns_.native(bus, cpu, tuning)) return true;
        if (cpu.mpr[3] == 0x6E && (cpu.pc == story::next_command || cpu.pc == story::prepare_checked || cpu.pc == story::prepare_unchecked) && tell_story(bus, cpu)) return true;
        if (cpu.pc == main_menu && extra_.sort_bags && mode == Mode::native && cpu.mpr[3] == 0x6A) tidy_bags(bus);
        if (mode == Mode::native && draw_and_move(bus, cpu)) return true;
        if (mode == Mode::verify) check_live(bus, cpu);
        if ((cpu.pc >> 14) != 1) return false;                         // $4000-$7fff
        const auto here = lookup()[cpu.pc & 0x3FFF];
        if (!here) return false;
        if (turns_.watching() && cpu.mpr[3] == 0x6B && cpu.pc >= 0x6F00 && cpu.pc < 0x7090) return false;      // covered by checking the whole turn
        for (std::size_t i = here - 1; i < routine_count && routine(i).address == cpu.pc; ++i)
            // A film's program and the ordinary one share banks, so the code decides.
            if (cpu.mpr[cpu.pc >> 13] == routine(i).bank && right_here(routine_right(), i) && code_matches(routine(i), view(bus))) return enter(i, bus, cpu);
        return false;
    }
public:

    // A move the C++ rules are playing can't be saved halfway: the plan isn't in
    // the game's memory. Saving waits for it to finish.
    bool busy() const { return turns_.playing(); }
    // After loading a saved state.
    void reset() { dragon::show = {}; theater.forget(); js.forget(); shop_compare::shown = -1; turns_.reset(); work_time_.clear(); pending_.clear(); watcher.forget(); guide.reset(); mouse.reset(); talk.next(); music_port::chip_song = -1; }

    static std::string name_of_enemy(std::span<const std::uint8_t> game, int slot) {
        if (language::is_japanese()) return {};
        const auto packed = story::AreaText(game).prepare(game[memory::work(0x2640)], game[memory::stats(std::uint32_t(0xE9D1 + slot))]);
        return translation::plain(translation::readable(packed, [&](std::uint8_t c) { return story::letter_group(game, c); }));
    }
    // For the list of quick saves: where the party is, as the game's own save list says it.
    static std::string place_name(const pce::Bus& bus) { return place_name(view(bus)); }
    static std::string place_name(std::span<const std::uint8_t> game) {
        return place_name(game, game[memory::work(0x348D)]);
    }
    static std::string place_name(std::span<const std::uint8_t> game, int number) {
        return number >= 0xFD ? story::listed_name(game, 0x6595, number - 0xFD) : story::listed_name(game, 0x6BCF, number < 0x52 ? number : 0);
    }
    static bool fighting(const pce::Bus& bus) { return view(bus)[memory::work(0x2083)] & 1; }
    // Minutes played; nothing before a game has begun.
    std::optional<int> time_played(const pce::Bus& bus) const {
        const auto game = view(bus); const int minutes = game[memory::work(0x2635)] | game[memory::work(0x2636)] << 8;
        return minutes == 0xFFFF ? std::nullopt : std::optional(minutes);
    }

    // The same in seconds.
    std::optional<std::uint64_t> clock(const pce::Bus& bus) const {
        const auto minutes = time_played(bus); if (!minutes) return std::nullopt;
        return std::uint64_t(*minutes) * 60 + std::uint64_t(std::clamp(60 - int(view(bus)[memory::in_code(0x68, kernel::at::seconds_part)]), 0, 59));
    }

    std::string report() const {
        std::ostringstream out; std::uint64_t total = 0;
        out << "rules:";
        for (std::size_t i = 0; i < routine_count; ++i) if (calls_[i]) { out << ' ' << routine(i).name << ' ' << calls_[i] << ','; total += calls_[i]; }
        for (std::size_t i = 0; i < live_count; ++i) if (live_calls_[i]) { out << ' ' << live(i).name << ' ' << live_calls_[i] << ','; total += live_calls_[i]; }
        for (std::size_t i = 0; i < moved_calls_.size(); ++i) if (moved_calls_[i]) { out << ' ' << finder()[int(i)].name << ' ' << moved_calls_[i] << ','; total += moved_calls_[i]; }
        out << " script commands " << calls_[script_index] << ", texts " << calls_[text_index] << ",";
        out << " total " << total << ", turns " << turns_.passes << " (" << turns_.mismatches << " differ, " << turns_.cues_played << " cues played), mismatches " << mismatches_ << ", unchecked " << pending_.size() + dropped_;
        if (std::getenv("ED_SOAK")) { out << "\nactions played:"; for (int i = 0; i < 256; ++i) if (turns_.actions_done[i]) out << ' ' << std::hex << i << 'x' << std::dec << turns_.actions_done[i]; }
        if (const char* file = std::getenv("ED_STRICT")) { out << "\n" << original.report(); original.save(file); }
        else if (extra_.original_code != static_cast<unsigned>(OriginalCode::Wish::allow)) out << "\n" << original.report();
        out << live_check_.report();
        return out.str();
    }

private:
    // Routines that work on the graphics chip as well as on memory.
    static constexpr std::size_t live_count = std::size(direction_live_table) + std::size(film_live_table) + std::size(letter_table) +
        std::size(kernel::live_table) + std::size(menu::live_table) + std::size(shop::live_table) + std::size(saves::live_table) + std::size(fight_flow::live_table) + std::size(areas::live_table) + std::size(fight::live_table) + std::size(glue::live_table) + std::size(links::live_table) + std::size(links::menu_live_table) + std::size(links::story_live_table) + std::size(links::rest_live_table) + std::size(links::map_live_table) + std::size(links::start_live_table) + std::size(links::japanese_live_table);
    static const LiveRoutine& live(std::size_t i) {
        static const auto all = [] {
            std::vector<LiveRoutine> r; const auto add = [&](const auto& table) { r.insert(r.end(), std::begin(table), std::end(table)); };
            add(direction_live_table); add(film_live_table); add(letter_table); add(kernel::live_table); add(menu::live_table); add(shop::live_table); add(saves::live_table); add(fight_flow::live_table); add(areas::live_table); add(fight::live_table); add(glue::live_table); add(links::live_table); add(links::menu_live_table); add(links::story_live_table); add(links::rest_live_table); add(links::map_live_table); add(links::start_live_table); add(links::japanese_live_table);
            return r;
        }();
        return all[i];
    }
    static const std::bitset<live_count>& live_here(int pc) {
        static const auto places = [] {                          // address -> the routines there, as bits
            std::vector<std::bitset<live_count>> t(0x4000);
            for (std::size_t i = 0; i < live_count; ++i) t[live(i).address & 0x3FFF].set(i);
            return t;
        }();
        return places[pc & 0x3FFF];
    }
    // ED_ORIGINAL="name,other*": leaves these to the original code, to find a wrong one.
    static bool left_out(std::string_view name) {
        static const std::string names = std::getenv("ED_ORIGINAL") ? std::getenv("ED_ORIGINAL") : ""; std::istringstream in(names);
        for (std::string n; std::getline(in, n, ',');) if (language::matches(name, n)) return true;
        return false;
    }
    // English doesn't use the Japanese version's own.
    static bool right_here(std::size_t i) { return right_here(live_right(), i) && (language::is_japanese() || !language::only_japanese(live(i).name)); }
    template <std::size_t n> static bool right_here(const std::bitset<n>& both, std::size_t i) { return both[i]; }
    static const std::bitset<live_count>& live_right() { static const auto t = [] { std::bitset<live_count> b; for (std::size_t i = 0; i < live_count; ++i) b[i] = !left_out(live(i).name); return b; }(); return t; }
    static bool fits(std::size_t i, const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto& r = live(i);
        return cpu.pc == r.address && cpu.mpr[cpu.pc >> 13] == r.bank && right_here(i) && (cpu.mpr[7] == 0x87 || (r.anywhere && !cpu.mpr[7])) && code_matches(r, bus.bytes->data());
    }
    bool draw_and_move(pce::Bus& bus, pce::Cpu& cpu) {
        if (cpu.mpr[1] != 0xF8) return false;
        return at_its_place(bus, cpu) || somewhere(bus, cpu);
    }
    // The routines of the films, wherever this film has them.
    static const moved::Finder& finder() { static const moved::Finder f(moved::core::table, moved::scenes::table); return f; }
    static int moved_here(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto* game = bus.bytes->data(); if (cpu.pc < 0x4000 || !moved::film_program(game)) return -1;
        const int i = finder().find(game, std::uint32_t(cpu.mpr[cpu.pc >> 13]) << 13 | (cpu.pc & 0x1FFF)); if (i < 0) return -1;
        return (cpu.mpr[7] == 0x87 || finder()[i].anywhere) && !left_out(finder()[i].name) ? i : -1;
    }
    bool somewhere(pce::Bus& bus, pce::Cpu& cpu) {
        const int i = moved_here(bus, cpu); if (i < 0) return false;
        unsigned cycles = 0; const DirectPicture direct(bus, cpu);
        if (!finder()[i].run({bus, cpu, &cycles})) { aside_ = finder()[i].name; return false; }
        ++moved_calls_[std::size_t(i)]; work_time_.owe(cpu, cycles); return true;
    }
    bool at_its_place(pce::Bus& bus, pce::Cpu& cpu) {
        if (cpu.pc >= 0x8000) return false;
        const auto& here = live_here(cpu.pc); if (here.none()) return false;
        for (std::size_t i = 0; i < live_count; ++i) if (here[i] && fits(i, bus, cpu)) {
            unsigned cycles = 0; const DirectPicture direct(bus, cpu);
            if (live(i).run({bus, cpu, &cycles})) { ++live_calls_[i]; work_time_.owe(cpu, cycles); return true; }
            aside_ = live(i).name;
        }
        return false;
    }
    // On copies of the whole machine: once with the C++, once with the original.
    void check_live(pce::Bus& bus, pce::Cpu& cpu) {
        if (!live_check_.on() || cpu.mpr[1] != 0xF8) return;
        if (const int i = moved_here(bus, cpu); i >= 0) {       // compared like the others
            static const auto all = [] { std::vector<LiveRoutine> l; for (std::size_t k = 0; k < finder().size(); ++k) l.push_back({finder()[int(k)].name, 0, 0, {}, finder()[int(k)].run}); return l; }(); const auto& same = all[std::size_t(i)];
            if (live_check_.wants(same, bus.vdc.video.sequence())) live_check_(same, bus, cpu);
            return;
        }
        if (cpu.pc >= 0x8000) return;
        const auto& here = live_here(cpu.pc); if (here.none()) return;
        for (std::size_t i = 0; i < live_count; ++i) if (here[i] && fits(i, bus, cpu) && live_check_.wants(live(i), bus.vdc.video.sequence())) live_check_(live(i), bus, cpu);
    }
    WorkTime work_time_;
    LiveCheck live_check_;
    bool ours_before_ = false;
    std::uint64_t live_calls_[live_count]{}; std::vector<std::uint64_t> moved_calls_ = std::vector<std::uint64_t>(finder().size());
    // The script engine and the text decoder. Returns whether the C++ took over.
    bool tell_story(pce::Bus& bus, pce::Cpu& cpu) {
        const std::span<std::uint8_t> game{bus.bytes->data(), bus.bytes->size()};
        if (!story::in_engine(cpu, game)) return false;
        const bool check = mode == Mode::verify;
        // The developers' own menu, still in the game. The setting is saved with
        // the player's options, so switching it off here has to clear it.
        if (!check) { auto& options = game[memory::work(0x2086)]; options = std::uint8_t((options & 0x7F) | (extra_.debug_menu ? 0x80 : 0)); }
        if (cpu.pc == story::next_command) {
            std::array<std::uint8_t, 8> map{}; for (int i = 0; i < 8; ++i) map[i] = cpu.mpr[i];
            MappedMemory memory(game, map, check);
            if (check) {
                const int place = game[memory::work(0x2093)] | game[memory::work(0x2094)] << 8; const auto at = std::uint32_t(cpu.mpr[place >> 13]) << 13 | std::uint32_t(place & 0x1FFF);
                if (!story::step(memory)) return false;
                std::snprintf(last_command_, sizeof last_command_, "command %02x %02x %02x %02x %02x at %02x:%04x", game[at], game[at + 1], game[at + 2], game[at + 3], game[at + 4], cpu.mpr[place >> 13], place);
                ++calls_[script_index];
                // The console stirs the random numbers at any moment, so they can't be compared.
                Effects effects; for (const auto& [at, value] : memory.kept) if (at < memory::work(0x2249) || at > memory::work(0x224B)) effects.writes.push_back({at, value});
                expect(script_index, story::next_command, cpu.sp, std::move(effects));
                return false;
            }
            // Pure thinking takes no time. Now and then the console gets a turn, in
            // case the script is waiting for something else to change.
            int done = 0; while (done < 64 && story::step(memory)) ++done;
            if (!done) return false;
            calls_[script_index] += done;
            for (int i = 4; i < 7; ++i) cpu.mpr[i] = memory.map[i];
            if (done == 64) cpu.pc = 0x6073;
            return true;
        }
        const auto text = story::prepare(game, cpu.a, cpu.pc == story::prepare_checked, check || language::is_japanese() ? TextChanges{} : text_changes_, check ? std::nullopt : mod_scripts::own_text(game, cpu.a));
        if (!text) return false;
        ++calls_[text_index]; if (!check) talk.story_text = (game[memory::work(0x207E)] | game[memory::work(0x207F)] << 8) == 0x3123;
        Effects effects; for (const auto& [at, value] : text->writes) effects.writes.push_back({at, value});
        if (check) {
            const auto stack = [&](unsigned sp) { return game[memory::work_ram | 0x100 | (sp & 0xFF)]; };
            expect(text_index, std::uint16_t((stack(cpu.sp + 1) | stack(cpu.sp + 2) << 8) + 1), std::uint8_t(cpu.sp + 2), std::move(effects));
            return false;
        }
        for (const auto& write : effects.writes) game[write.address] = write.value;
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
        return true;
    }
    // Every time the main menu opens.
    static constexpr std::uint16_t main_menu = 0x6256;
    static void tidy_bags(pce::Bus& bus) {
        auto* game = bus.bytes->data();
        if (game[memory::in_code(0x6A, main_menu)] != 0xC7 || game[memory::in_code(0x6A, main_menu + 1)] != 0x80) return;
        for (int who = 0; who < party_slots; ++who) {
            std::array<std::uint8_t, bag_size> bag; auto* at = game + memory::stats(0xEA05) + who * bag_size;
            std::copy_n(at, bag_size, bag.begin()); sort_bag(bag); std::copy(bag.begin(), bag.end(), at);
        }
    }
    void expect(std::size_t index, std::uint16_t pc, std::uint8_t sp, Effects effects) {
        if (pending_.size() >= 16) { pending_.erase(pending_.begin()); ++dropped_; }
        pending_.push_back({index, pc, sp, std::move(effects)});
    }
    TextChanges text_changes_; std::uint64_t looked_ = 0;

    struct Pending { std::size_t routine; std::uint16_t return_pc; std::uint8_t return_sp; Effects effects; };
    std::vector<Pending> pending_;
    static constexpr std::size_t routine_count = std::size(rewritten) + std::size(party_table) + std::size(walking_table) + std::size(save_table) + std::size(direction_table) + std::size(film_table) + std::size(letter_rules) + std::size(kernel::table) + std::size(menu::table) + std::size(fight::table) + std::size(glue::table);
    static constexpr std::size_t script_index = routine_count, text_index = routine_count + 1;
    static const char* name_of(std::size_t i) { return i == script_index ? "script command" : i == text_index ? "text" : routine(i).name; }
    std::uint64_t calls_[routine_count + 2]{}, mismatches_ = 0, dropped_ = 0;

    // Every rewritten routine, ordered by address so that those sharing one are together.
    static const Routine& routine(std::size_t i) {
        static const auto all = [] {
            std::array<Routine, routine_count> r{};
            auto to = r.begin(); const auto add = [&](const auto& table) { to = std::copy(std::begin(table), std::end(table), to); };
            add(rewritten); add(party_table); add(walking_table); add(save_table); add(direction_table); add(film_table); add(letter_rules); add(kernel::table); add(menu::table); add(fight::table); add(glue::table);
            std::stable_sort(r.begin(), r.end(), [](const auto& a, const auto& b) { return a.address < b.address; });
            return r;
        }();
        return all[i];
    }
    static const std::bitset<routine_count>& routine_right() { static const auto t = [] { std::bitset<routine_count> b; for (std::size_t i = 0; i < routine_count; ++i) b[i] = !left_out(routine(i).name); return b; }(); return t; }
    static const std::vector<std::uint16_t>& lookup() {           // address -> first routine there, plus one
        static const auto table = [] {
            std::vector<std::uint16_t> t(0x4000);
            for (std::size_t i = routine_count; i-- > 0;) t[routine(i).address & 0x3FFF] = std::uint16_t(i + 1);
            return t;
        }();
        return table;
    }

    std::filesystem::path folder_; const pce::Bus* playing_ = nullptr;
    char last_command_[80] = "";
    AfterEnding after_ending_;
    bool stop_requested_ = false, told_read_ = false, headed_ = false; std::set<std::string> told_; std::uint64_t note_at_ = 0;
    std::string notice_;
    std::optional<OriginalCode::Stretch> stopped_at_;
    TurnPlayer turns_;

    static std::span<const std::uint8_t> view(const pce::Bus& bus) { return {bus.bytes->data(), bus.bytes->size()}; }

    bool enter(std::size_t index, pce::Bus& bus, pce::Cpu& cpu) {
        const auto game = view(bus); const auto& routine = LiveRules::routine(index);
        if (cpu.mpr[1] != 0xF8 || cpu.mpr[7] != 0x87 || !code_matches(routine, game)) return false;
        auto effects = routine.run(game, {cpu.a, cpu.x, cpu.y}, mode == Mode::verify ? Tuning{} : tuning);
        if (!effects) { aside_ = routine.name; return false; }
        const std::uint16_t next = effects->go_on ? effects->go_on : routine.exit;
        ++calls_[index];
        if (mode == Mode::verify) {
            const auto stack = [&](unsigned sp) { return game[memory::work_ram | 0x100 | (sp & 0xFF)]; };
            // The console stirs the random numbers at any moment; this check isn't part of a watched turn.
            if (routine.bank != 0x6B) std::erase_if(effects->writes, [](const auto& w) { return w.address >= memory::random_low && w.address <= memory::random_entropy; });
            if (pending_.size() >= 16) { pending_.erase(pending_.begin()); ++dropped_; }
            pending_.push_back({index, next ? next : std::uint16_t((stack(cpu.sp + 1) | stack(cpu.sp + 2) << 8) + 1), std::uint8_t(next ? cpu.sp : cpu.sp + 2), *effects});
            return false;
        }
        for (const auto& write : effects->writes) (*bus.bytes)[write.address] = write.value;
        if (effects->a) { cpu.a = *effects->a; cpu.nz(cpu.a); }
        if (effects->x) cpu.x = *effects->x;
        if (effects->y) cpu.y = *effects->y;
        if (effects->zero) cpu.p = std::uint8_t(*effects->zero ? cpu.p | pce::Z : cpu.p & ~pce::Z);
        if (effects->carry) cpu.p = std::uint8_t(*effects->carry ? cpu.p | pce::C : cpu.p & ~pce::C);
        cpu.p &= ~pce::T;
        if (next) { cpu.pc = next; return true; }
        const std::uint16_t low = pce::pop(bus, cpu), high = pce::pop(bus, cpu);
        cpu.pc = std::uint16_t((low | high << 8) + 1);
        return true;
    }

    void finish_check(const pce::Bus& bus, const pce::Cpu& cpu) {
        const auto want = pending_.back(); pending_.pop_back();
        const auto game = view(bus); const auto& e = want.effects;
        // Later writes to the same place count.
        const auto wrong = std::find_if(e.writes.begin(), e.writes.end(), [&](const auto& w) {
            return game[w.address] != w.value && std::none_of(&w + 1, e.writes.data() + e.writes.size(), [&](const auto& later) { return later.address == w.address; }); });
        const bool same = wrong == e.writes.end() &&
            (!e.carry || *e.carry == bool(cpu.p & pce::C)) && (!e.zero || *e.zero == bool(cpu.p & pce::Z)) && (!e.a || *e.a == cpu.a) && (!e.x || *e.x == cpu.x) && (!e.y || *e.y == cpu.y);
        if (same) return;
        ++mismatches_;
        if (wrong == e.writes.end()) std::fprintf(stderr, "rules differ: %s (result)\n", name_of(want.routine));
        else std::fprintf(stderr, "rules differ: %s (%02X:%04X is %02X, C++ says %02X)%s\n", name_of(want.routine), unsigned(wrong->address >> 13), unsigned(wrong->address & 0x1FFF), game[wrong->address], wrong->value, want.routine == script_index ? last_command_ : "");
    }
};

} // namespace ed
