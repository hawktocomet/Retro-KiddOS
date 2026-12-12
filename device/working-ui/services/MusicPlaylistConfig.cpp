// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MusicPlaylistConfig.hpp"

#include <fstream>
#include <string>
#include <system_error>

namespace KiddosServices {

MusicPlaybackMode readMusicPlaybackMode(
    const std::filesystem::path& playlist) {
    const auto config = playlist / "playlist.conf";
    std::error_code error;
    const auto status = std::filesystem::symlink_status(config, error);
    if (error || !std::filesystem::is_regular_file(status))
        return MusicPlaybackMode::Music;

    std::ifstream input(config);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "playback_mode=story")
            return MusicPlaybackMode::Story;
    }
    return MusicPlaybackMode::Music;
}

} // namespace KiddosServices
