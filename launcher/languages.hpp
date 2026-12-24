// What the launcher does for people who add a language: writes down the game's texts,
// checks the files, and makes copies without any of the game's own words.
#pragma once
#include "../src/port/language_files.hpp"
#include "../src/port/text_export.hpp"
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

namespace languages {

namespace fs = std::filesystem; namespace translation = ed::translation;
using Lines = std::vector<std::string>;                              // what is told afterwards

inline std::string with_dots(int n) { auto s = std::to_string(n); for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(std::size_t(i), ","); return s; }
inline void write(const fs::path& to, const std::string& what) {
    std::error_code none; fs::create_directories(to.parent_path(), none);
    std::ofstream out(to, std::ios::binary | std::ios::trunc); out << what; out.flush(); if (!out) throw std::runtime_error("The file could not be written: " + to.filename().string());
}

inline constexpr const char* all_texts_file = "All texts.pot";
inline Lines write_all_texts(const fs::path& folder, const fs::path& data, const std::function<void(const std::string&, double)>& report) {
    const std::string doing = "Reading the texts from your disc"; report(doing, 0);
    const auto all = ed::text_export::all_texts(data / "ed_en_02.iso", data / "japanese.dif", [&](double part) { report(doing, part); });
    if (all.size() < 1000) throw std::runtime_error("The texts could not be read from the game's data. Setting the game up again may help.");
    std::string out = ed::text_export::head(""); for (const auto& e : all) out += translation::write_po(e);
    write(folder / all_texts_file, out);
    return {with_dots(int(all.size())) + " texts are in \"All texts.pot\", in the folder languages.", "To begin a language, copy that file and name the copy after it,", "for example Deutsch.po. Then fill in what stands after msgstr.", "Free programs such as Poedit make that easier.",
        "README.txt in the same folder explains everything."};
}

// Every file in the folder: how far it is, and what the game can't show.
inline Lines check(const fs::path& folder) {
    const auto files = ed::language::files_in(folder); if (files.empty()) return {"There is no language in the folder yet.", "\"Write out all texts\" is how to begin one."};
    Lines out;
    for (const auto& f : files) {
        const auto pack = ed::language::read(f); if (!pack) { out.push_back(f.name + ": can't be opened."); continue; }
        const int percent = pack->texts ? pack->translated * 100 / pack->texts : 0;
        out.push_back(f.name + ": " + with_dots(pack->translated) + " of " + with_dots(pack->texts) + " texts, " + (percent == 0 && pack->translated ? "less than 1" : std::to_string(percent)) + "%" + (pack->problems.empty() ? "" : ". Problems: " + std::to_string(pack->problems.size())));
        for (std::size_t i = 0; i < pack->problems.size() && i < 3; ++i) out.push_back("   Line " + std::to_string(pack->problems[i].line) + ": " + pack->problems[i].text);
        auto list = f.path; list.replace_extension(".problems.txt"); std::error_code none;
        if (pack->problems.empty()) { fs::remove(list, none); continue; }
        std::string all; for (const auto& p : pack->problems) all += "Line " + std::to_string(p.line) + ": " + p.text + "\r\n"; write(list, all);
        if (pack->problems.size() > 3) out.push_back("   All of them are in " + f.name + ".problems.txt");
    }
    return out;
}

// The same translations, but the English is only there as a number that the game can compare.
inline std::string for_sharing(const std::string& file) {
    std::vector<translation::Problem> none; std::string out;
    for (auto& e : translation::read_po(file, none)) {
        if (!e.id.empty() && (e.text.empty() || e.unsure)) continue;
        if (!e.id.empty() && e.context != "port" && !(e.id.size() == 17 && e.id[0] == '#')) e.id = translation::code_of(e.id);
        e.notes.clear(); out += translation::write_po(e);
    }
    return out;
}
inline Lines share(const fs::path& folder) {
    int count = 0;
    for (const auto& f : ed::language::files_in(folder)) {
        std::ifstream in(f.path, std::ios::binary); const std::string file((std::istreambuf_iterator<char>(in)), {});
        write(folder / "for sharing" / f.path.filename(), for_sharing(file)); ++count;
    }
    if (!count) return {"There is no language in the folder yet."};
    return {"Done. The copies are in languages, in the folder \"for sharing\".", "They have the translation, but none of the original's words.", "Others put such a file into their own folder languages.", "Keep your own file: only that one can be worked on."};
}

} // namespace languages
