// The console's backup memory: 2048 bytes with a battery, shared by all games.
// Its format belongs to the System Card, so save files made here work with the
// real console and with emulators:
//
//   0   "HUBM"
//   4   end of the memory, 6 end of the part in use, both as addresses from 8000
//   16  the files, one after the other: length (with these 16 bytes), a number that
//       makes the sum of all bytes after it zero, a name of 12 bytes, the contents.
//       A length of 0 ends the list.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ed {

class BackupMemory {
public:
    static constexpr int size = 2048, header = 16, name_size = 12;
    using Bytes = std::array<std::uint8_t, size>;
    explicit BackupMemory(const Bytes& bytes) : bytes(bytes) {}
    Bytes bytes;

    bool formatted() const;
    struct File { std::string name; int at, length; bool intact; };   // where its contents are
    std::vector<File> files() const;
    std::optional<File> find(std::string_view name) const;
    std::span<const std::uint8_t> contents(const File& f) const { return std::span(bytes).subspan(std::size_t(f.at), std::size_t(f.length)); }
    int room() const;                                                // for the contents of one more file
    // Replaces the file's beginning, or makes a new file. False: no room, nothing has changed.
    bool write(std::string_view name, std::span<const std::uint8_t> data);

private:
    int word(int at) const { return bytes[std::size_t(at)] | bytes[std::size_t(at) + 1] << 8; }
    void word(int at, int value) { bytes[std::size_t(at)] = std::uint8_t(value); bytes[std::size_t(at) + 1] = std::uint8_t(value >> 8); }
    int used() const { return word(6) - 0x8000; }
    int end() const { return word(4) - 0x8000; }
    int sum(int at, int length) const { int s = 0; for (int i = 0; i < length; ++i) s += bytes[std::size_t(at + i)]; return s & 0xFFFF; }
};

} // namespace ed
