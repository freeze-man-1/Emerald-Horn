#include "script_export.hpp"
#include "../port/text_export.hpp"

namespace ed::modding {

void each_area(const std::filesystem::path& disc, const std::function<void(DiscScripts&&, const std::function<std::string(int)>&)>& what, const std::function<void(double)>& part) {
    namespace texts = text_export;
    texts::DataTrack track(disc); const auto program = track.bytes(0x41000, 12 * 0x2000); if (program.size() < 12 * 0x2000) return;
    Bytes ram(0x100 * 0x2000); std::copy(program.begin(), program.end(), ram.begin() + 0x68 * 0x2000);
    const auto reads = [&](std::string_view text) { return translation::readable(text, [&](std::uint8_t c) { return story::letter_group(ram, c); }); };
    // The names of places, as the list of saves has them.
    const std::function<std::string(int)> place = [&](int number) {
        const auto list = std::uint32_t(number >= 0xFD ? 0x6595 : 0x6BCF); auto at = memory::in_code(0x71, list); for (int skip = number >= 0xFD ? number - 0xFD : number < 0x52 ? number : 0; skip > 0;) if (!ram[at++]) --skip;
        std::string packed; while (ram[at] && packed.size() < 40) packed += char(ram[at++]);
        return translation::plain(reads(packed));
    };
    for (std::size_t at = texts::area_offset; at < texts::last_area; at += texts::area_step) {
        if (part) part(double(at) / double(texts::last_area));
        if (at == texts::one_with_pictures) continue;
        const auto data = track.bytes(at, texts::area_size); DiscScripts d{int(at >> 18), AreaScripts(data), {}}; if (!d.scripts.ok()) continue;
        for (const auto& [group, lines] : texts::area_texts(data)) for (const auto& line : lines) d.texts[group].push_back(reads(line));
        what(std::move(d), place);
    }
}

std::string write_out_scripts(const std::filesystem::path& disc, const std::filesystem::path& mods, const std::function<void(double)>& part) {
    const auto folder = mods / dump_folder; std::error_code none; std::filesystem::create_directories(folder, none);
    int files = 0; bool good = true;
    const auto write = [&](const std::string& name, const std::string& text) { std::ofstream out(folder / name, std::ios::binary | std::ios::trunc); out << text; good &= bool(out.flush()); };
    each_area(disc, [&](DiscScripts&& d, const auto& place) { char name[24]; std::snprintf(name, sizeof name, "area-%02x.js", unsigned(d.area)); write(name, dump_area(d.area, d.scripts, d.texts, place)); ++files; }, part);
    if (!files) return "The game's disc could not be read";
    write("README.txt", dump_readme);
    return good ? "Written into the folder mods/" + std::string(dump_folder) : "The folder mods/" + std::string(dump_folder) + " can't be written";
}

} // namespace ed::modding
