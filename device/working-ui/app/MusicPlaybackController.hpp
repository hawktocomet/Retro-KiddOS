/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#pragma once

#include "../navigation/Navigation.hpp"

namespace KiddosServices {
class MusicWorkflow;
}

struct UI;

namespace KiddosApp {

class MusicPlaybackController {
public:
    explicit MusicPlaybackController(KiddosServices::MusicWorkflow& workflow);

    bool restoreUI(UI& ui);
    bool playSelectedTrack(UI& ui, int playlistIndex, int trackIndex);
    bool previousTrack(UI& ui);
    bool nextTrack(UI& ui);
    bool advanceIfFinished(UI& ui);
    bool togglePause();

    KiddosNavigation::Screen openNowPlaying(
        KiddosNavigation::Screen currentScreen);
    KiddosNavigation::Screen closeNowPlaying() const;
    KiddosNavigation::Screen closeIfPlaybackEnded(
        KiddosNavigation::Screen currentScreen) const;

    bool playing() const;
    bool paused() const;
    int currentTrackIndex() const;

private:
    bool refreshResources(UI& ui, bool updateArtwork);

    KiddosServices::MusicWorkflow& workflow_;
    KiddosNavigation::Screen returnScreen_ = KiddosNavigation::Home;
};

} // namespace KiddosApp
