// Mods in JavaScript, without any of the game: a made-up area with a few scripts, the real script
// engine, and mods as text. Run it with scripts/check-scripts.sh.
#include "../src/modding/js_mods.hpp"
#include "../src/port/story_memory.hpp"
#include <cstdio>
#include <fstream>

using namespace ed;

static int failures = 0;
#define CHECK(what) do { if (!(what)) { std::printf("FAILED line %d  %s\n", __LINE__, #what); ++failures; } } while (0)

struct Console {                                                     // memory with one area: room 13 has a table with script 2a
    std::vector<std::uint8_t> ram = std::vector<std::uint8_t>(0x200000);
    static constexpr int area = 0x70, block = area << 13, list = 0x100, tables = 0x180, table = 0x190, script = 0x200;
    std::uint8_t& work(int at) { return ram[memory::work(std::uint32_t(at))]; }
    std::uint8_t& stats(int at) { return ram[memory::stats(std::uint32_t(at))]; }
    void word(std::size_t at, int v) { ram[at] = std::uint8_t(v); ram[at + 1] = std::uint8_t(v >> 8); }
    Console() {
        work(0x203F) = area; work(0x2643) = 0x03; work(0x2F49) = area; word(block + 10, list); word(std::size_t(block + list + 2 * 0x13), tables); word(std::size_t(block + tables), table);
        ram[block + table] = 0x2A; word(std::size_t(block + table + 1), script);
        for (const int b : {0xA4, 5, 0xB0}) ram[std::size_t(block + script + at_++)] = std::uint8_t(b);      // the game's own: sets story flag 5
        // The variables: byte 1 is $263a, word 5 is $2068.
        ram[memory::in_code(0x6E, 0x6741)] = 0x3A; ram[memory::in_code(0x6E, 0x67B4)] = 0x26; ram[memory::in_code(0x6E, 0x682B)] = 0x68; ram[memory::in_code(0x6E, 0x685C)] = 0x20;
        ram[memory::in_code(0x6E, 0x6740 + 0x21)] = 0x53; ram[memory::in_code(0x6E, 0x67B3 + 0x21)] = 0x32;
    }
    // Runs script 2a the way "call" does, and says how many commands it took. -1: something the engine can't do.
    int run(int most = 100000) {
        std::array<std::uint8_t, 8> map{0xFF, 0xF8, 0x68, 0x6E, 0, 0, 0, 0x87}; MappedMemory m(ram, map, false);
        const auto start = std::size_t(block + 0x300); for (const int b : {0xA0, 0x2A, table & 255, table >> 8, 0xB0}) ram[start + std::size_t(begin_++)] = std::uint8_t(b);
        begin_ = 0; m.show(area); m.write_word(0x2093, 0x8300); m.write(0x2092, 0); m.write(0x2097, 1); m.write(0x2ABD, area); m.write(0x2AE3, 1);
        for (int i = 0; i < most; ++i) { if (m.read(m.word(0x2093)) == 0xB0 && m.read(0x2AE3) == 1) return m.read(0x2092) ? -2 : i; if (!story::step(m)) return -1; }
        return -3;
    }
    bool flag(int n) { return stats(0xECF4 + n / 8) >> (n & 7) & 1; }
private:
    int at_ = 0, begin_ = 0;
};

struct Folders {
    std::filesystem::path root = std::filesystem::temp_directory_path() / "ed-mods-test"; std::vector<modding::JsMods::Folder> all;
    Folders() { std::filesystem::remove_all(root); }
    ~Folders() { std::filesystem::remove_all(root); }
    Folders& add(const std::string& name, const std::string& code, const std::string& json = "") {
        std::filesystem::create_directories(root / name / "scripts"); std::ofstream(root / name / "scripts" / "a.js") << code; if (!json.empty()) std::ofstream(root / name / "mod.json") << json;
        all.push_back({name, root / name}); return *this;
    }
};
static std::string problem_of(const std::string& code) { Folders f; f.add("m", code); modding::JsMods js; js.load(f.all); return js.mods.at(0).problem; }

int main() {
    { Console c; CHECK(c.run() > 0 && c.flag(5) && !c.flag(6)); }    // no mods: as ever
    {   // One script stands in for the game's, runs that too, and branches both ways.
        Folders f; f.add("m", "after('03/13/0/2A', s => { s.setFlag(6); s.if(storyFlag(5), () => s.setFlag(7), () => s.setFlag(8)); s.unless(storyFlag(5), () => s.setFlag(9)); });");
        modding::JsMods js; js.load(f.all); Console c; CHECK(js.mods[0].problem.empty() && js.mods[0].scripts == 1); CHECK(c.run() > 0 && c.flag(5) && c.flag(6) && c.flag(7) && !c.flag(8) && !c.flag(9));
    }
    CHECK(mod_scripts::all.empty());
    {   // Jumps that are too long for one byte, loops, calls by name, else-if.
        Folders f; f.add("m", R"(
            replace('03/13/00/2a', s => {
                s.set('t0', 0); s.while(below(get('t0'), 10), () => { for (let i = 0; i < 100; ++i) s.setFlag(20); s.set('t0', plus(get('t0'), 1)); });
                s.if(same(get('t0'), 9), () => s.setFlag(1), same(get('t0'), 10), () => s.setFlag(2), () => s.setFlag(3));
                s.doWhile(() => { s.set('t0', minus(get('t0'), 1)); return above(get('t0'), 4); });
                s.if(same(get('t0'), 4), () => { for (let i = 0; i < 100; ++i) s.setFlag(20); s.call('deep/one'); s.jump('end'); });
                s.setFlag(9); s.label('end'); });
            add('deep/one', s => { s.setFlag(10); s.call('deep/two'); s.setFlag(12); });
            add('deep/two', s => s.setFlag(11));)");
        modding::JsMods js; js.load(f.all); Console c; CHECK(js.mods[0].problem.empty()); CHECK(c.run() > 0); CHECK(!c.flag(5) && !c.flag(1) && c.flag(2) && !c.flag(3) && !c.flag(9) && c.flag(10) && c.flag(11) && c.flag(12));
        // A state that was saved in the middle goes on without the mod.
        auto ram = c.ram; mod_scripts::all.clear(); c.ram = ram; CHECK(c.run() > 0 && c.flag(5));
    }
    {   // The later mod wins and can run the earlier one; both are told.
        Folders f; f.add("a", "replace('03/13/00/2a', s => { s.setFlag(6); s.original(); });").add("b", "before('03/13/00/2a', s => s.setFlag(7));", R"({"name": "Second", "author": "Me"})");
        modding::JsMods js; js.load(f.all); Console c; CHECK(c.run() > 0 && c.flag(5) && c.flag(6) && c.flag(7)); CHECK(js.mods[0].clashes.empty() && js.mods[1].clashes.size() == 1 && js.mods[1].name == "Second" && js.mods[1].author == "Me");
    }
    {   // Another area: not ours. A script the game has not: added.
        Folders f; f.add("m", "replace('04/13/00/2a', s => s.setFlag(6)); add('03/13/00/2b', s => s.setFlag(7));"); modding::JsMods js; js.load(f.all); Console c; CHECK(c.run() > 0 && c.flag(5) && !c.flag(6));
        const auto there = mod_scripts::instead_of(c.ram, Console::table, 0x2B); CHECK(there && c.ram[std::size_t(there->bank) << 13 | (there->at & 0x1FFF)] == 0xA4);
    }
    {   // Mistakes switch off that mod only, and say where.
        CHECK(problem_of("\nreplace('03/13/00/2a', s => {\n  s.fly(3);\n});").starts_with("a.js, line 3: ")); CHECK(problem_of("let a = ;").find("line 1") != std::string::npos);
        CHECK(problem_of("\n\nreplace('03/13/00/2a', s => { s.set('nonsense', 1); });") == "a.js, line 3: there is no variable called \"nonsense\"");
        CHECK(problem_of("replace('somewhere', s => {});").find("is no place of a script") != std::string::npos); CHECK(problem_of("replace('03/13/00/2a', s => s.jump('x'));").find("no label") != std::string::npos);
        CHECK(problem_of("for (;;) {}").find("round and round") != std::string::npos); CHECK(problem_of("const a = []; for (;;) a.push('x'.repeat(1e6) + a.length);").find("memory") != std::string::npos); CHECK(problem_of("const f = () => f(); f();").find("a.js") != std::string::npos);
        CHECK(problem_of("replace('03/13/00/2a', s => s.say('\\u4e00'));").find("letter") != std::string::npos && problem_of("replace('03/13/00/2a', s => s.say('caf\\u00e9'));").find("font") != std::string::npos); CHECK(problem_of("replace('03/13/00/2a', s => s.say('{nothing}'));").find("means nothing") != std::string::npos);
        CHECK(problem_of("on('sunrise', () => {});").find("no event") != std::string::npos); CHECK(problem_of("game.money = 5;").find("nobody plays yet") != std::string::npos);
        CHECK(problem_of("if (typeof Date !== 'undefined' || typeof require !== 'undefined' || typeof fetch !== 'undefined' || typeof std !== 'undefined') throw new Error('too much');").empty());
        CHECK(problem_of("replace('03/13/00/2a', s => { for (let i = 0; i < 9000; ++i) s.setFlag(1); });").find("too long") != std::string::npos);
        CHECK(problem_of("add('x', s => s.call('y'));").find("no mod has a script") != std::string::npos);
        Folders f; f.add("bad", "oops();").add("good", "after('03/13/00/2a', s => s.setFlag(6));"); modding::JsMods js; js.load(f.all); Console c; CHECK(c.run() > 0 && c.flag(6) && !js.mods[0].problem.empty() && js.mods[1].problem.empty());
    }
    {   // Hooks.
        Folders f; f.add("m", R"(
            on('fightWon', () => { for (const m of game.party) m.hp += 10; game.money += 5; game.setFlag(30); game.message('won ' + game.random(1000)); });
            on('damage', d => { if (d.attacker.isEnemy) d.amount /= 2; else d.amount = 1e9; });
            on('levelUp', e => game.message('level ' + e.level + ' ' + e.who.slot)); on('areaEntered', e => game.message('room ' + e.room)); on('itemUsed', e => { game.give(e.item); });
            on('frame', () => { if (game.money === 77) throw new Error('enough'); });)");
        modding::JsMods js; js.load(f.all); CHECK(js.mods[0].problem.empty() && js.any_hooks()); Console c; const auto next = [&] { js.watch(c.ram); };
        c.stats(0xE80A) = 1; c.stats(0xE87F) = 5; c.stats(0xEABB) = 12; c.stats(0xE99D) = 3; c.work(0x263A) = 3; c.work(0x263B) = 0x13; c.work(0x20F3) = 0xC0; next(); next();
        CHECK(js.take_message().empty()); c.work(0x2083) = 1; next(); c.work(0x35B6) = 1; next(); CHECK(c.stats(0xE87F) == 5); c.work(0x2083) = 0; c.work(0x35B6) = 0; next();
        CHECK(c.stats(0xE87F) == 12 && c.stats(0xE7AE) == 5 && c.flag(30)); const auto first = js.take_message(); CHECK(first.starts_with("won "));
        c.stats(0xE99D) = 4; next(); CHECK(js.take_message() == "level 4 0"); c.work(0x263B) = 0x14; for (int i = 0; i < 6; ++i) next(); CHECK(js.take_message() == "room 20" && js.take_message().empty());
        js.item_used(9, 0); next(); CHECK(c.stats(0xEA05) == 9);
        CHECK(js.change_damage(c.ram, 5, 0, 101, false) == 50 && js.change_damage(c.ram, 0, 5, 101, true) == 65535);
        c.stats(0xE7AE) = 77; next(); CHECK(js.mods[0].problem.find("enough") != std::string::npos && !js.any_hooks() && js.change_damage(c.ram, 5, 0, 101, false) == 101 && js.take_message().find("switched off") != std::string::npos);
    }
    {   // Endless hooks are stopped, and writing while damage is worked out is refused.
        Folders f; f.add("a", "on('frame', () => { for (;;); });").add("b", "on('damage', () => { game.money = 1; });"); modding::JsMods js; js.load(f.all); Console c; js.watch(c.ram); js.watch(c.ram);
        CHECK(js.mods[0].problem.find("round and round") != std::string::npos); CHECK(js.change_damage(c.ram, 0, 5, 7, false) == 7 && js.mods[1].problem.find("d.amount") != std::string::npos);
    }
    std::puts(failures ? "some checks failed" : "all fine"); return failures != 0;
}
