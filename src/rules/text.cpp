#include "text.hpp"

namespace ed {

std::uint8_t Unpacker::next() {
    std::uint8_t byte;
    if (copying) {
        --copying;
        byte = window[from++];
    } else {
        if (!flags_left) { flags = source(); flags_left = 8; }
        --flags_left;
        const bool plain = flags & 0x80;
        flags <<= 1;
        if (plain) byte = source();
        else {
            from = source();
            int length;
            if (have_spare) length = spare;
            else { spare = source(); length = spare >> 4; spare &= 15; }
            have_spare = !have_spare;
            copying = length + 1;
            byte = window[from++];
        }
    }
    return window[here++] = byte;
}

std::string prepare_text(const TextSource& source) {
    std::string out, phrase; std::size_t in_phrase = 0; bool inside = false;
    const auto read = [&]() -> std::uint8_t {
        if (!inside) return source.next();
        if (in_phrase < phrase.size()) return std::uint8_t(phrase[in_phrase++]);
        return 0;
    };
    const auto put = [&](int c) { out.push_back(char(c)); };
    bool name_open = false, quote_open = false;
    int c = read();
    for (;;) {
        // Codes 2, 3, 10, 11 and 15 take a decimal number, stored as one byte.
        const auto number_after = [&](int code) {
            put(code);
            std::uint8_t number = 0;
            for (c = read(); c >= '0' && c <= '9'; c = read()) number = std::uint8_t(number * 10 + c - '0');
            put(number);
        };
        // Codes 1d and 1e take one digit, and mean something else without it.
        const auto digit_after = [&](int with, int without) {
            c = read();
            if (c < '0' || c > '9') { put(without); return; }
            put(with); put(c - '0'); name_open = false; c = read();
        };
        const auto colour = [&](int number) { put(0x15); put(number); name_open = false; c = read(); };
        switch (c) {
        case 0x00:
            if (inside) { inside = false; c = read(); continue; }
            if (name_open) put(0x0C);
            return out;
        case 0x02: case 0x03: case 0x10: case 0x11: case 0x15: number_after(c); break;
        case 0x1C: number_after(0x13); break;
        case 0x07: put(quote_open ? 7 : 6); quote_open = !quote_open; name_open = false; c = read(); break;
        case 0x0D: put(name_open ? 0x0C : 0x0D); name_open = false; c = read(); break;
        case 0x13: name_open = true; put(0x12); c = read(); break;
        case 0x16: colour(2); break;
        case 0x17: colour(4); break;
        case 0x18: colour(3); break;
        case 0x19: colour(5); break;
        case 0x1A: colour(1); break;
        case 0x1B: colour(7); break;
        case 0x1D: digit_after(0x1D, 0x1A); break;
        case 0x1E: digit_after(0x1E, 0x1B); break;
        case 0x1F: phrase = source.shared(read()); in_phrase = 0; inside = true; c = read(); break;
        default: put(c); name_open = false; c = read();
        }
        if (out.size() > 4096) return out;                       // not text at all
    }
}

std::string spell_out(std::string_view text, const std::function<std::string(std::uint8_t)>& group, int depth) {
    std::string out;
    for (const char ch : text) {
        const auto c = std::uint8_t(ch);
        if (c >= 0x80 && depth < 6) out += spell_out(group(c), group, depth + 1);
        else if (c >= 32 && c < 127) out += ch;
        else { constexpr char hex[] = "0123456789abcdef"; out += '<'; out += hex[c >> 4]; out += hex[c & 15]; out += '>'; }
    }
    return out;
}

bool TextChanges::add(std::string_view line) {
    const auto arrow = line.find(" => ");
    if (arrow == std::string_view::npos || arrow == 0) return false;
    const auto after = line.substr(arrow + 4);
    std::string bytes;
    for (std::size_t i = 0; i < after.size(); ++i) {
        const auto digit = [&](std::size_t at) { const char c = at < after.size() ? after[at] : ' '; return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
        if (after[i] == '<' && digit(i + 1) >= 0 && digit(i + 2) >= 0 && i + 3 < after.size() && after[i + 3] == '>') {
            const int value = digit(i + 1) * 16 + digit(i + 2);
            if (!value) return false;
            bytes += char(value); i += 3;
        } else if (after[i] >= 32 && after[i] < 127) bytes += after[i];
        else return false;                                       // the game's font only has plain letters
    }
    if (bytes.size() > 240) return false;
    changes[std::string(line.substr(0, arrow))] = bytes;
    return true;
}

const std::string* TextChanges::find(const std::string& plain) const {
    const auto found = changes.find(plain);
    return found == changes.end() ? nullptr : &found->second;
}

} // namespace ed
