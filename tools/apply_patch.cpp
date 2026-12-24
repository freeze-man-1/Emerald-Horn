// The patch program on its own:  apply_patch PATCH.xdelta ORIGINAL RESULT
#include "../launcher/patch.hpp"
#include <cstdio>
int main(int count, char** words) {
    if (count != 4) { std::puts("apply_patch PATCH.xdelta ORIGINAL RESULT"); return 2; }
    try { patch::apply(std::filesystem::path(words[1]), std::filesystem::path(words[2]), std::filesystem::path(words[3])); std::puts("Done."); return 0; }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; }
}
