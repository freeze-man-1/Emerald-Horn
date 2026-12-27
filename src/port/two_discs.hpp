// The other language's data, laid over the disc that is read. Only the data track is
// touched; the music and the voices on it are the same in both.
#pragma once
#include "../rules/disc_difference.hpp"
#include "dragon_show.hpp"
#include "language.hpp"
#include "pce/sector.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace ed {

class OverlaidDisc : public pce::SectorProvider {
public:
    OverlaidDisc(std::shared_ptr<pce::SectorProvider> disc, DiscDifference difference) : disc(std::move(disc)), difference(std::move(difference)), start(data_track(*this->disc)) {}
    pce::Sector read(std::uint32_t lba) override {
        auto sector = disc->read(lba);
        if (const auto other = difference.pieces.find(lba - start); lba >= start && other != difference.pieces.end()) std::copy(other->second.begin(), other->second.end(), reinterpret_cast<char*>(sector.data()));
        return sector;
    }
    pce::AudioSector read_audio(std::uint32_t lba) override { return disc->read_audio(lba); }
    bool audio_playable(std::uint32_t lba) const override { return disc->audio_playable(lba); }
    pce::ProgramTrackLookup program_track(std::uint32_t lba) const override { return disc->program_track(lba); }
    bool has_subchannel() const override { return disc->has_subchannel(); }
    std::optional<pce::SubchannelSector> read_subchannel(std::uint32_t lba) override { return disc->read_subchannel(lba); }
    const pce::CdToc& toc() const override { return disc->toc(); }
    static std::uint32_t data_track(const pce::SectorProvider& disc) {
        const auto& toc = disc.toc(); for (unsigned i = 0; i < toc.track_count; ++i) if (toc.tracks[i].type & 4) return toc.tracks[i].index1_lba;
        return 0;
    }
private:
    std::shared_ptr<pce::SectorProvider> disc; DiscDifference difference; std::uint32_t start;
};

namespace language {
inline Language language_of(pce::SectorProvider& disc) {
    try { if (disc.read(OverlaidDisc::data_track(disc) + std::uint32_t(telling_byte / 2048))[std::size_t(telling_byte % 2048)] == byte_in_japanese) return japanese; }
    catch (const pce::SectorReadError&) {}                           // not this game's disc
    return english;
}
inline void keep_names(pce::SectorProvider& disc) {
    constexpr std::uint32_t sector = 0x53000 / 2048, place = 0x71 * 0x2000;
    english_names.clear(); if (language_of(disc) != english) return;
    std::vector<std::uint8_t> memory(0x100 * 0x2000);
    try { for (std::uint32_t i = 0; i < 4; ++i) { const auto piece = disc.read(OverlaidDisc::data_track(disc) + sector + i); for (std::size_t b = 0; b < 2048; ++b) memory[place + i * 2048 + b] = std::uint8_t(piece[b]); } }
    catch (const pce::SectorReadError&) { return; }
    english_names = std::move(memory);
}
// The disc in the wanted language, as far as its data is there. Sets `now` to what it really is.
inline std::shared_ptr<pce::SectorProvider> disc_in(std::shared_ptr<pce::SectorProvider> disc, Language wanted, const std::filesystem::path& other_data) {
    if (wanted == japanese && !other_data.empty()) {
        keep_names(*disc);
        std::ifstream file(other_data, std::ios::binary);
        if (auto difference = file ? DiscDifference::read(file) : std::nullopt) disc = std::make_shared<OverlaidDisc>(std::move(disc), std::move(*difference));
    }
    now = language_of(*disc);
    dragon::keep_picture([&](std::uint32_t sector) { return disc->read(OverlaidDisc::data_track(*disc) + sector); });
    return disc;
}
} // namespace language

} // namespace ed
