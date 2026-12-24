// The other language's data, laid over the disc that is read. Only the data track is
// touched; the music and the voices on it are the same in both.
#pragma once
#include "../rules/disc_difference.hpp"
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
// The disc in the wanted language, as far as its data is there. Sets `now` to what it really is.
inline std::shared_ptr<pce::SectorProvider> disc_in(std::shared_ptr<pce::SectorProvider> disc, Language wanted, const std::filesystem::path& other_data) {
    if (wanted == japanese && !other_data.empty()) {
        std::ifstream file(other_data, std::ios::binary);
        if (auto difference = file ? DiscDifference::read(file) : std::nullopt) disc = std::make_shared<OverlaidDisc>(std::move(disc), std::move(*difference));
    }
    now = english;
    try { if (disc->read(OverlaidDisc::data_track(*disc) + std::uint32_t(telling_byte / 2048))[std::size_t(telling_byte % 2048)] == byte_in_japanese) now = japanese; }
    catch (const pce::SectorReadError&) {}                           // not this game's disc
    return disc;
}
} // namespace language

} // namespace ed
