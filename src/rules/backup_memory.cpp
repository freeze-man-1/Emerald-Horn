#include "backup_memory.hpp"
#include <algorithm>

namespace ed {

bool BackupMemory::formatted() const {
    return std::string_view(reinterpret_cast<const char*>(bytes.data()), 4) == "HUBM" && end() > header && end() <= size && used() >= header && used() + 2 <= end();
}

std::vector<BackupMemory::File> BackupMemory::files() const {
    std::vector<File> list; if (!formatted()) return list;
    for (int at = header; at + header <= used();) {
        const int length = word(at); if (length < header || at + length > used()) break;
        list.push_back({std::string(bytes.begin() + at + 4, bytes.begin() + at + header), at + header, length - header, ((sum(at + 4, length - 4) + word(at + 2)) & 0xFFFF) == 0});
        at += length;
    }
    return list;
}

std::optional<BackupMemory::File> BackupMemory::find(std::string_view name) const {
    for (const auto& f : files()) if (f.name == name) return f;
    return std::nullopt;
}

int BackupMemory::room() const { return formatted() ? std::max(end() - used() - header - 2, 0) : 0; }

bool BackupMemory::write(std::string_view name, std::span<const std::uint8_t> data) {
    if (!formatted() || name.size() != name_size) return false;
    auto file = find(name); const int grows = int(data.size()) - (file ? file->length : -header);
    if (grows > 0) {
        if (used() + grows + 2 > end()) return false;
        if (file) std::copy_backward(bytes.begin() + file->at + file->length, bytes.begin() + used(), bytes.begin() + used() + grows);     // makes room before the next file
        else { file = File{std::string(name), used() + header, 0, true}; std::copy(name.begin(), name.end(), bytes.begin() + used() + 4); }
        file->length = int(data.size()); word(file->at - header, file->length + header);
        word(6, used() + grows + 0x8000); word(used(), 0);
    }
    std::copy(data.begin(), data.end(), bytes.begin() + file->at);
    const int at = file->at - header; word(at + 2, -sum(at + 4, file->length + header - 4));
    return true;
}

} // namespace ed
