// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MusicPlaylistConfig.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (condition) {
        std::cout << "PASS: " << message << '\n';
    } else {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
}

int main() {
    namespace fs = std::filesystem;
    using KiddosServices::readMusicPlaybackMode;

    std::string temporary = "/tmp/kiddos-playlist-config-XXXXXX";
    char* created = mkdtemp(temporary.data());
    if (!created) return EXIT_FAILURE;
    const fs::path playlist(created);
    check(readMusicPlaybackMode(playlist) == MusicPlaybackMode::Music,
          "missing config keeps existing playlists in Music mode");

    const fs::path config = playlist / "playlist.conf";
    {
        std::ofstream output(config);
        output << "playback_mode=story\r\n";
    }
    check(readMusicPlaybackMode(playlist) == MusicPlaybackMode::Story,
          "playlist.conf enables Story mode");

    {
        std::ofstream output(config, std::ios::trunc);
        output << "playback_mode=unknown\n";
    }
    check(readMusicPlaybackMode(playlist) == MusicPlaybackMode::Music,
          "unknown mode values safely default to Music");

    const fs::path outside = playlist / "outside.conf";
    {
        std::ofstream output(outside);
        output << "playback_mode=story\n";
    }
    fs::remove(config);
    fs::create_symlink(outside, config);
    check(readMusicPlaybackMode(playlist) == MusicPlaybackMode::Music,
          "symlinked config is ignored");

    fs::remove_all(playlist);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
