/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#pragma once

#include "../navigation/Navigation.hpp"
#include "../screens/ScreenState.hpp"

#include <string>

namespace KiddosServices {
class MusicWorkflow;
}

struct UI;

namespace KiddosApp {

class MusicPlaybackController {
public:
    explicit MusicPlaybackController(KiddosServices::MusicWorkflow& workflow);

    bool restoreUI(UI& ui);
    bool playPlaylist(UI& ui, int playlistIndex,
                      KiddosScreens::MediaBrowserState& state);
    bool playSelectedTrack(UI& ui, int playlistIndex, int trackIndex);
    bool previousTrack(UI& ui);
    bool nextTrack(UI& ui);
    bool advanceIfFinished(UI& ui);
    bool togglePause(UI& ui);
    bool seekRelative(UI& ui, double seconds);
    bool toggleShuffle();
    bool updateProgress(UI& ui);
    bool checkpointProgress();
    void stopAndRemember(UI& ui);
    int currentPlaylistIndex() const;
    bool playing() const;
    bool paused() const;
    void setLegacyPlaybackDefaults(bool shuffle);
    bool shuffleEnabled() const;
    bool storyMode() const;

    KiddosNavigation::Screen closeIfPlaybackEnded(
        KiddosNavigation::Screen currentScreen) const;

    int currentTrackIndex() const;

private:
    bool refreshResources(UI& ui, bool updateArtwork);

    KiddosServices::MusicWorkflow& workflow_;
    std::string displayedTitle_;
    std::string displayedArtist_;
    std::string displayedCount_;
    std::string displayedElapsed_;
    std::string displayedDuration_;
};

} // namespace KiddosApp
