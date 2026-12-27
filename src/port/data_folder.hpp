// Where everything goes that the game makes: data/ beside the program. A launcher that looks
// after the game names a folder of its own (RECOMPLAUNCHER_DATA). What was set up there is
// found again when the game is started without that launcher.
#pragma once
#include <cstdlib>
#include <filesystem>

namespace ed {

// Is a launcher in charge? Then ours doesn't show its window.
inline bool looked_after() { const char* said = std::getenv("RECOMPLAUNCHER"); return said && *said == '1'; }

inline std::filesystem::path data_folder(const std::filesystem::path& game) {
#ifdef _WIN32
    if (const wchar_t* named = _wgetenv(L"RECOMPLAUNCHER_DATA"); named && *named) return named;
#else
    if (const char* named = std::getenv("RECOMPLAUNCHER_DATA"); named && *named) return named;
#endif
    std::error_code none; const auto usual = game / "data", other = game / "recompdata";
    return !std::filesystem::exists(usual / "ed_en.cue", none) && std::filesystem::exists(other / "ed_en.cue", none) ? other : usual;
}

} // namespace ed
