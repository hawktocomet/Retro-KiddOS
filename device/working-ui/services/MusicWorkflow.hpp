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
    bool resumePlaylist(int playlistIndex);
    bool previousTrack();
    bool nextTrack();
    bool advanceIfFinished();

    bool togglePause();
    bool updatePlaybackState();
    void setLegacyPlaybackDefaults(bool shuffle, bool repeatPlaylist);
    bool toggleShuffle();
    bool toggleRepeatPlaylist();
    bool shuffleEnabled() const { return shuffle_; }
    bool repeatPlaylistEnabled() const { return repeatPlaylist_; }
    void stop();

    int currentPlaylistIndex() const { return currentPlaylist_; }
    int currentTrackIndex() const { return currentTrack_; }
    const std::string& currentPath() const { return currentPath_; }
    const KiddosMusicPlaylist* currentPlaylist() const;
    const MusicTrack* currentTrack() const;
    const MusicPlaybackState& playbackState() const { return playbackState_; }

    bool playing() const;
    bool paused() const;

private:
    bool moveTrack(int direction);
    bool startTrack(int playlistIndex, int trackIndex,
                    double startPositionSeconds, bool reloadOptions);
    bool buildOrder(int playlistIndex, int firstTrack);
    bool loadPlaybackOptions(int playlistIndex, bool& shuffle,
                             bool& repeatPlaylist) const;
    bool savePlaybackOptions() const;
    void clearResumeBookmark(int playlistIndex) const;
    void clearPlayback();

    int currentPlaylist_ = -1;
    int currentTrack_ = -1;
    std::string currentPath_;
    std::vector<int> playbackOrder_;
    int playbackOrderCursor_ = -1;
    bool shuffle_ = false;
    bool repeatPlaylist_ = true;
    bool legacyShuffle_ = false;
    bool legacyRepeatPlaylist_ = true;
    MusicPlaybackState playbackState_;
};

} // namespace KiddosServices
