// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>
#include <vector>

struct Game {
    std::string name;
    std::string rom;
    std::string platform;
    std::string image;
    bool available = false;
};

struct Movie {
    std::string title;
    std::string path;
    std::string artwork;
};

struct TVShow {
    std::string title;
    std::string directory;
    std::string artwork;
    std::vector<std::string> episodes;
};

struct MusicTrack {
    std::string title;
    std::string path;
};

enum class MusicPlaybackMode {
    Music,
    Story
};

struct KiddosMusicPlaylist {
    std::string title;
    std::string path;
    std::string artwork;
    std::vector<MusicTrack> tracks;
    MusicPlaybackMode playbackMode = MusicPlaybackMode::Music;
};

enum class WifiStatus {
    Unknown,
    Disconnected,
    Connected
};

struct WifiNetwork {
    std::string path;
    std::string name;
    int strength = 0;
    std::string security;
    std::string state;
    bool saved = false;
    bool autoConnect = false;
};
