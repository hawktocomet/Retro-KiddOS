// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../models/Models.hpp"
#include "MusicLauncher.hpp"

#include <string>
#include <vector>

namespace KiddosServices {

class MusicWorkflow {
public:
    bool restoreCurrentTrack();
    bool playTrack(int playlistIndex, int trackIndex);
    bool previousTrack();
    bool nextTrack();
    bool advanceIfFinished();

    bool togglePause();
    bool seek(double seconds);
    bool updatePlaybackState();
    void setPlaybackOptions(bool shuffle, bool repeatPlaylist);
    void stop();

    int currentPlaylistIndex() const { return currentPlaylist_; }
    int currentTrackIndex() const { return currentTrack_; }
    const std::string& currentPath() const { return currentPath_; }
    const KiddosMusicPlaylist* currentPlaylist() const;
    const MusicTrack* currentTrack() const;
    const MusicPlaybackState& playbackState() const { return playbackState_; }
    int resumeTrackIndex(int playlistIndex) const;
    double resumePositionSeconds(int playlistIndex, int trackIndex) const;

    bool playing() const;
    bool paused() const;

private:
    bool moveTrack(int direction);
    bool buildOrder(int playlistIndex, int firstTrack);
    void clearResumeBookmark(int playlistIndex) const;
    void clearPlayback();

    int currentPlaylist_ = -1;
    int currentTrack_ = -1;
    std::string currentPath_;
    std::vector<int> playbackOrder_;
    int playbackOrderCursor_ = -1;
    bool shuffle_ = false;
    bool repeatPlaylist_ = true;
    MusicPlaybackState playbackState_;
};

} // namespace KiddosServices
