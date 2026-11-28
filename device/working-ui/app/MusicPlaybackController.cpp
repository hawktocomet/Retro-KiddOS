/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#include "MusicPlaybackController.hpp"

#include "../services/MusicWorkflow.hpp"
#include "../ui/UI.hpp"

namespace KiddosApp {

MusicPlaybackController::MusicPlaybackController(
    KiddosServices::MusicWorkflow& workflow)
    : workflow_(workflow) {}

bool MusicPlaybackController::restoreUI(UI& ui) {
    if (!workflow_.restoreCurrentTrack())
        return false;
    return refreshResources(ui, true);
}

bool MusicPlaybackController::refreshResources(UI& ui, bool updateArtwork) {
    const auto* playlist = workflow_.currentPlaylist();
    const auto* track = workflow_.currentTrack();
    if (!playlist || !track)
        return false;

    if (updateArtwork) {
        loadMusicArtwork(ui, playlist->artwork.empty()
            ? track->path : playlist->artwork);
    }

    constexpr SDL_Color muted = {155, 177, 215, 255};
    constexpr SDL_Color white = {245, 248, 255, 255};

    destroyText(ui.musicNowPlayingPlaylist);
    ui.musicNowPlayingPlaylist = makeText(
        ui.renderer, ui.footerFont, playlist->title.c_str(), muted);
    destroyText(ui.musicNowPlayingTitle);
    ui.musicNowPlayingTitle = makeText(
        ui.renderer, ui.labelFont, track->title.c_str(), white);
    return true;
}

bool MusicPlaybackController::playSelectedTrack(
    UI& ui, int playlistIndex, int trackIndex) {
    const bool resuming =
        playlistIndex == workflow_.currentPlaylistIndex() &&
        trackIndex == workflow_.currentTrackIndex() &&
        !workflow_.currentPath().empty() &&
        workflow_.paused();

    if (!workflow_.playTrack(playlistIndex, trackIndex))
        return false;

    return refreshResources(ui, !resuming);
}

bool MusicPlaybackController::previousTrack(UI& ui) {
    if (!workflow_.previousTrack())
        return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::nextTrack(UI& ui) {
    if (!workflow_.nextTrack())
        return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::advanceIfFinished(UI& ui) {
    if (!workflow_.advanceIfFinished())
        return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::togglePause() {
    return workflow_.togglePause();
}

KiddosNavigation::Screen MusicPlaybackController::openNowPlaying(
    KiddosNavigation::Screen currentScreen) {
    if (!workflow_.playing())
        return currentScreen;

    if (currentScreen != KiddosNavigation::NowPlaying)
        returnScreen_ = currentScreen;
    return KiddosNavigation::NowPlaying;
}

KiddosNavigation::Screen MusicPlaybackController::closeNowPlaying() const {
    return returnScreen_;
}

KiddosNavigation::Screen MusicPlaybackController::closeIfPlaybackEnded(
    KiddosNavigation::Screen currentScreen) const {
    if (currentScreen == KiddosNavigation::NowPlaying &&
        !workflow_.playing() && !workflow_.paused())
        return returnScreen_;
    return currentScreen;
}

bool MusicPlaybackController::playing() const {
    return workflow_.playing();
}

bool MusicPlaybackController::paused() const {
    return workflow_.paused();
}

int MusicPlaybackController::currentTrackIndex() const {
    return workflow_.currentTrackIndex();
}

} // namespace KiddosApp
