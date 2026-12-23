#include "save_file.hpp"
#include <utility>

namespace ed {
namespace {

// Every bit, highest first, also goes through the checksum.
struct Checksum {
    std::uint8_t value = 0;
    void add(bool bit) {
        const bool carry = value & 0x80;
        value = std::uint8_t(value << 1 | bit);
        if (carry) value ^= 0xA1;
    }
};

struct BitWriter {
    std::array<std::uint8_t, save_size> bytes{}; int at = 0; Checksum sum;
    void put(unsigned value, int bits) {
        while (bits--) {
            const bool bit = value >> bits & 1;
            sum.add(bit);
            if (at < save_size * 8 && bit) bytes[at / 8] |= std::uint8_t(0x80 >> at % 8);
            ++at;
        }
    }
};

struct BitReader {
    std::span<const std::uint8_t, save_size> bytes; int at = 0; Checksum sum;
    unsigned get(int bits) {
        unsigned value = 0;
        while (bits--) {
            const bool bit = at < save_size * 8 && (bytes[at / 8] >> (7 - at % 8) & 1);
            sum.add(bit); value = value << 1 | bit; ++at;
        }
        return value;
    }
};

SaveGame read(BitReader& in) {
    SaveGame s;
    s.order = order_from_number(std::uint8_t(in.get(7)));
    each_saved(s, [&](std::uint8_t& value, int bits) { value = std::uint8_t(in.get(bits)); });
    return s;
}

} // namespace

std::array<std::uint8_t, save_size> pack_save(const SaveGame& s) {
    BitWriter out;
    out.put(order_number(s.order), 7);
    each_saved(s, [&](std::uint8_t value, int bits) { out.put(value, bits); });
    out.put(out.sum.value, 8);
    return out.bytes;
}

std::optional<SaveGame> unpack_save(std::span<const std::uint8_t, save_size> bytes) {
    BitReader in{bytes};
    const auto s = read(in);
    const auto wanted = in.sum.value;
    if (in.get(8) != wanted) return std::nullopt;
    return s;
}

SaveGame read_damaged_save(std::span<const std::uint8_t, save_size> bytes) { BitReader in{bytes}; return read(in); }

// Sort by moving the largest to the end each time, and remember where it was.
std::uint8_t order_number(std::array<std::uint8_t, party_slots> order) {
    unsigned number = 0;
    for (int last = party_slots - 1; last > 0; --last) {
        int largest = last;
        for (int i = 0; i < last; ++i) if (order[i] >= order[largest]) largest = i;
        std::swap(order[largest], order[last]);
        number = number * (last + 1) + largest;
    }
    return std::uint8_t(number);
}

std::array<std::uint8_t, party_slots> order_from_number(std::uint8_t number) {
    std::array<std::uint8_t, party_slots> order{0, 1, 2, 3, 4};
    for (int last = 1; last < party_slots; ++last) {
        std::swap(order[number % (last + 1)], order[last]);
        number = std::uint8_t(number / (last + 1));
    }
    return order;
}

} // namespace ed
