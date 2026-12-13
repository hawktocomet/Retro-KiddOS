// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../models/Models.hpp"
#include "MusicLauncher.hpp"
#include "StoryProgressStore.hpp"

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
    bool checkpointProgress();
    bool seekRelative(double seconds);
    void setLegacyPlaybackDefaults(bool shuffle);
    bool toggleShuffle();
    bool shuffleEnabled() const;
    bool storyMode() const;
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
    bool loadPlaybackOptions(int playlistIndex, bool& shuffle) const;
    bool savePlaybackOptions() const;
    void clearResumeBookmark(int playlistIndex) const;
    bool saveStoryProgress(double positionSeconds, bool rewindPending);
    void clearStoryProgress(int playlistIndex) const;
    bool restartChangedStoryTrack();
    void clearPlayback();

    int currentPlaylist_ = -1;
    int currentTrack_ = -1;
    std::string currentPath_;
    std::vector<int> playbackOrder_;
    int playbackOrderCursor_ = -1;
    bool shuffle_ = false;
    bool legacyShuffle_ = false;
    MusicPlaybackState playbackState_;
    StoryProgressStore storyProgress_;
    StoryFileIdentity storyTrackIdentity_;
    bool storyRewindPending_ = false;
    double storyRewindTarget_ = 0.0;
};

} // namespace KiddosServices
