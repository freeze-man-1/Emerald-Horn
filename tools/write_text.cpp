// Writes every text of the game as a file for translators, or checks such a file.
//   write_text data/ed_en_02.iso data/japanese.dif > "English.pot"
//   write_text --check "languages/Deutsch.po"
#include "../src/port/text_export.hpp"
#include <iostream>
#include <iterator>

int main(int count, char** given) {
    if (count == 3 && std::string(given[1]) == "--check") {
        std::ifstream in(given[2], std::ios::binary); const std::string file((std::istreambuf_iterator<char>(in)), {}); ed::translation::Pack pack; pack.read(file);
        for (const auto& p : pack.problems) std::cout << "line " << p.line << ": " << p.text << "\n";
        std::cout << pack.translated << " of " << pack.texts << " texts, " << pack.letters.size() << " letters of its own, " << pack.problems.size() << " problems\n"; return !pack.problems.empty();
    }
    if (count < 2) { std::cerr << "write_text <data track> [<japanese.dif>], or --check <file.po>\n"; return 2; }
    const auto all = ed::text_export::all_texts(given[1], count > 2 ? given[2] : ""); std::cout << ed::text_export::head("");
    for (const auto& e : all) std::cout << ed::translation::write_po(e);
    std::cerr << all.size() << " texts\n"; return all.empty();
}
