#include "statistics.hpp"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace ed {

namespace {
struct Entry { const char *name, *label; std::uint64_t Statistics::*value; };
constexpr Entry entries[] = {
    {"pictures", "", &Statistics::pictures}, {"battles_won", "Battles won", &Statistics::won}, {"battles_escaped", "Battles escaped", &Statistics::escaped},
    {"battles_lost", "Battles lost", &Statistics::lost}, {"enemies_defeated", "Enemies defeated", &Statistics::defeated}, {"steps", "Steps", &Statistics::steps},
    {"pulse_earned", "Pulse earned", &Statistics::earned}, {"pulse_spent", "Pulse spent", &Statistics::spent}, {"saves", "Times saved", &Statistics::saves}};
}

std::string clock_text(std::uint64_t seconds) {
    char text[32]; std::snprintf(text, sizeof text, "%llu:%02u:%02u", static_cast<unsigned long long>(seconds / 3600), unsigned(seconds / 60 % 60), unsigned(seconds % 60)); return text;
}

bool Statistics::load(const std::filesystem::path& path) {
    *this = {}; std::ifstream in(path); if (!in) return false;
    for (std::string line; std::getline(in, line);) {
        const auto equals = line.find('='); if (equals == std::string::npos || line[0] == '#') continue;
        std::string name; std::istringstream(line.substr(0, equals)) >> name; std::istringstream text(line.substr(equals + 1)); std::uint64_t value = 0;
        if (text >> value) for (const auto& e : entries) if (name == e.name) this->*e.value = value;
    }
    return true;
}
bool Statistics::save(const std::filesystem::path& path) const {
    auto fresh = path; fresh += ".new";
    {
        std::ofstream out(fresh, std::ios::trunc);
        out << "# What you have done so far, for F1 > Statistics. Delete this file to start again.\n# " << clock_text(seconds()) << " played\n";
        for (const auto& e : entries) out << e.name << " = " << this->*e.value << '\n';
        if (!out.flush()) return false;
    }
    std::error_code problem; std::filesystem::rename(fresh, path, problem); return !problem;
}
std::vector<std::pair<std::string, std::string>> Statistics::lines() const {
    std::vector<std::pair<std::string, std::string>> out{{"Time played", clock_text(seconds())}};
    for (const auto& e : entries) if (*e.label) out.push_back({e.label, std::to_string(this->*e.value)});
    return out;
}

void Watcher::look(const Glance& now) {
    if (now.playing) ++so_far.pictures;
    if (known_) so_far.saves += now.saves - before_.saves;
    // The game's clock only ever goes on by one: anything else is a game that was loaded or begun.
    const bool same_game = known_ && now.playing && before_.playing && now.minutes >= before_.minutes && now.minutes <= before_.minutes + 1;
    if (same_game) {
        if (before_.fighting && now.fighting) {
            if (!before_.outcome && now.outcome) { if (now.outcome == 1) ++so_far.won; else if (now.outcome == 2) ++so_far.lost; else if (now.outcome == 3) ++so_far.escaped; }
            for (std::size_t i = 0; i < now.down.size(); ++i) so_far.defeated += before_.enemies[i] && !before_.down[i] && now.enemies[i] && now.down[i];
        }
        // After a defeat the game soon goes back to how things were before.
        if (now.outcome == 2) going_back_ = 600; else if (going_back_) --going_back_;
        const bool lost = going_back_ > 0;
        if (!lost && now.gold > before_.gold) so_far.earned += now.gold - before_.gold;
        if (!lost && now.gold < before_.gold) so_far.spent += before_.gold - now.gold;
        const int across = std::abs(now.x - before_.x), down = std::abs(now.y - before_.y);
        if (!now.fighting && now.area == before_.area && across <= 1 && down <= 1 && (across || down)) ++so_far.steps;
    }
    known_ = true; before_ = now;
}

} // namespace ed
