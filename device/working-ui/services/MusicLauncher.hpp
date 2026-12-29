// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once
#include "../models/Models.hpp"

#include <string>

namespace KiddosServices {

struct MusicPlaybackState {
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    std::string trackTitle;
    std::string artist;
    std::string album;
    bool hasPosition = false;
    bool hasDuration = false;
};

bool launchMusic(const MusicTrack& track, double startPositionSeconds = 0.0);
void stopMusic();
bool pauseMusic();
bool resumeMusic();
bool seekMusic(double positionSeconds);
bool musicPaused();
bool musicPlaying();
bool musicEndedNaturally();
bool queryMusicPlaybackState(MusicPlaybackState& state, bool positionOnly = false);
}
