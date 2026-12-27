// The developers' check that nothing is lost between the disc and JavaScript: writes out every script of
// every area, runs the .js through the engine that mods use, puts the scripts together again and compares
// each with the original, byte by byte and text by text. It needs the player's disc and prints only numbers.
//
//     scripts/check-scripts.sh ED_EN_02.ISO [FOLDER]      FOLDER: keep the .js files there
#include "../src/modding/js_mods.hpp"
#include "../src/modding/script_export.hpp"
#include <cstdio>
#include <fstream>

using namespace ed::modding;

int main(int count, char** given) {
    if (count < 2) { std::puts("usage: check_scripts DISC [FOLDER]"); return 2; }
    int areas = 0, scripts = 0, same = 0, texts = 0, names = 0, unread = 0, bytes = 0, wrong = 0; std::size_t written = 0, structured = 0, jumps = 0;
    each_area(given[1], [&](DiscScripts&& d, const auto& place) {
        ++areas; const auto js = dump_area(d.area, d.scripts, d.texts, place); written += js.size();
        if (count > 2) std::ofstream(std::filesystem::path(given[2]) / ("area-" + id_of(d.area, {}).substr(0, 2) + ".js"), std::ios::binary) << js;
        std::map<std::string, const Entry*> known; std::map<int, bool> reached; for (const auto& e : d.scripts.entries) { known[id_of(d.area, e)] = &e; reached[e.start] = false; ++names; }
        for (std::size_t at = 0; (at = js.find("    s.", at)) != js.npos; at += 6) { const auto word = js.substr(at + 4, 8); structured += word.starts_with("s.if(") || word.starts_with("s.unless") || word.starts_with("s.while(") || word.starts_with("s.loop(") || word.starts_with("s.doWhil"); jumps += word.starts_with("s.jump") || word.starts_with("s.shortJ") || word.starts_with("s.goOnAt"); }
        const auto result = check_dump("area", js, [&](const std::string& id) { const auto e = known.find(id); return e == known.end() ? 0 : e->second->start; },
            [&](const std::string& id, const auto& parts, const auto& said) -> std::string {
                const auto e = known.find(id); if (e == known.end()) return "is no script of this area";
                const auto flow = d.scripts.follow(e->second->start); std::map<int, int> want, have; if (!flow.good) return "can't be read";
                for (const auto& i : flow.code) for (int k = 0; k < i.size; ++k) want[i.at + k] = d.scripts.byte(i.at + k);
                for (const auto& [at, all] : parts) for (std::size_t k = 0; k < all.size(); ++k) if (!have.emplace(at + int(k), all[k]).second) return "writes a byte twice";
                reached[e->second->start] = true; bytes += int(want.size());
                if (want != have) { char where[80] = ""; for (const auto& [at, b] : want) if (!have.contains(at) || have[at] != b) { std::snprintf(where, sizeof where, "differs at %04x: %02x there, %s%02x made", unsigned(at), unsigned(b), have.contains(at) ? "" : "nothing ", unsigned(have[at])); break; } return *where ? where : "makes too much"; }
                const auto group = d.texts.find(e->second->group);
                for (const auto& [line, text] : said) if (group == d.texts.end() || line >= int(group->second.size()) || group->second[std::size_t(line)] != text) return "line " + std::to_string(line) + " reads differently";
                return "";
            });
        if (!result.problem.empty()) { std::printf("area %02x: %s\n", unsigned(d.area), (result.problem).c_str()); ++wrong; }
        for (const auto& one : result.different) std::printf("  %s\n", one.c_str());
        for (const auto& [start, done] : reached) if (!done) { ++unread; if (unread < 20) std::printf("  area %02x: the script at %04x was left out\n", unsigned(d.area), unsigned(start)); }
        scripts += result.scripts; same += result.same; texts += result.texts;
    });
    std::printf("%d areas, %d places in the lists, %d scripts, %d the same, %d different, %d left out, %d bytes, %d texts\n", areas, names, scripts, same, scripts - same, unread, bytes, texts);
    std::printf("%zu KB of JavaScript, %zu branches and loops, %zu jumps to labels\n", written / 1024, structured, jumps);
    return areas && same == scripts && !unread && !wrong ? 0 : 1;
}
