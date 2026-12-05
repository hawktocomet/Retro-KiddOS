/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#include "MusicPlaybackController.hpp"

#include "../services/MusicWorkflow.hpp"
#include "../ui/UI.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace KiddosApp {
namespace {

std::string formatTime(double seconds) {
    const int total = std::max(0, static_cast<int>(seconds));
    const int hours = total / 3600;
    const int minutes = (total / 60) % 60;
    const int remainder = total % 60;
    char buffer[32];
    if (hours > 0)
        std::snprintf(buffer, sizeof(buffer), "%d:%02d:%02d",
                      hours, minutes, remainder);
    else
        std::snprintf(buffer, sizeof(buffer), "%d:%02d",
                      total / 60, remainder);
    return buffer;
}

void replaceText(Text& target, UI& ui, TTF_Font* font,
                 const std::string& value, SDL_Color color,
                 std::string& previous) {
    if (previous == value && target.texture) return;
    destroyText(target);
    target = makeText(ui.renderer, font, value.c_str(), color);
    previous = value;
}

} // namespace

MusicPlaybackController::MusicPlaybackController(
    KiddosServices::MusicWorkflow& workflow)
    : workflow_(workflow) {}

bool MusicPlaybackController::restoreUI(UI& ui) {
    if (!workflow_.restoreCurrentTrack()) return false;
    return refreshResources(ui, true);
}

bool MusicPlaybackController::refreshResources(UI& ui, bool updateArtwork) {
    const auto* playlist = workflow_.currentPlaylist();
    const auto* track = workflow_.currentTrack();
    if (!playlist || !track) return false;

    if (updateArtwork) {
        loadMusicArtwork(ui, playlist->artwork.empty()
            ? track->path : playlist->artwork);
    }

    constexpr SDL_Color muted = {155, 177, 215, 255};
    constexpr SDL_Color white = {245, 248, 255, 255};
    replaceText(ui.musicNowPlayingPlaylist, ui, ui.footerFont,
                "PLAYLIST / ALBUM: " + playlist->title,
                muted, displayedPlaylist_);
    replaceText(ui.musicNowPlayingTitle, ui, ui.labelFont,
                track->title, white, displayedTitle_);

    char count[48];
    std::snprintf(count, sizeof(count), "TRACK %d OF %zu",
                  workflow_.currentTrackIndex() + 1, playlist->tracks.size());
    replaceText(ui.musicNowPlayingCount, ui, ui.footerFont,
                count, muted, displayedCount_);
    updateProgress(ui);
    return true;
}

bool MusicPlaybackController::playPlaylist(
    UI& ui, int playlistIndex,
    KiddosScreens::MediaBrowserState& state) {
    const int trackIndex = workflow_.resumeTrackIndex(playlistIndex);
    if (!playSelectedTrack(ui, playlistIndex, trackIndex)) return false;
    state.music.selectedRow = playlistIndex;
    state.musicPlaylistIndex = playlistIndex;
    state.musicTracks.selectedRow = trackIndex;
    state.musicTracks.scrollOffset = std::max(0, trackIndex - 7);
    return true;
}

bool MusicPlaybackController::playSelectedTrack(
    UI& ui, int playlistIndex, int trackIndex) {
    const bool resuming =
        playlistIndex == workflow_.currentPlaylistIndex() &&
        trackIndex == workflow_.currentTrackIndex() &&
        !workflow_.currentPath().empty() && workflow_.paused();
    if (!workflow_.playTrack(playlistIndex, trackIndex)) return false;
    return refreshResources(ui, !resuming);
}

bool MusicPlaybackController::previousTrack(UI& ui) {
    if (!workflow_.previousTrack()) return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::nextTrack(UI& ui) {
    if (!workflow_.nextTrack()) return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::advanceIfFinished(UI& ui) {
    if (!workflow_.advanceIfFinished()) return false;
    refreshResources(ui, true);
    return true;
}

bool MusicPlaybackController::togglePause(UI& ui) {
    workflow_.updatePlaybackState();
    const bool changed = workflow_.togglePause();
    updateProgress(ui);
    return changed;
}

bool MusicPlaybackController::seek(double seconds) {
    return workflow_.seek(seconds);
}

bool MusicPlaybackController::updateProgress(UI& ui) {
    workflow_.updatePlaybackState();
    const auto& playback = workflow_.playbackState();
    const auto* track = workflow_.currentTrack();
    if (track) {
        const std::string title = playback.trackTitle.empty()
            ? track->title : playback.trackTitle;
        replaceText(ui.musicNowPlayingTitle, ui, ui.labelFont,
                    title, {245,248,255,255}, displayedTitle_);
    }
    std::string metadata = playback.artist;
    if (!metadata.empty() && !playback.album.empty())
        metadata += "  /  ";
    if (!playback.album.empty()) metadata += playback.album;
    replaceText(ui.musicNowPlayingArtist, ui, ui.footerFont,
                metadata, {185,200,225,255}, displayedArtist_);
    ui.musicProgressKnown = false;
    ui.musicProgress = 0.0;
    if (playback.hasDuration && playback.durationSeconds > 0.0) {
        ui.musicProgressKnown = playback.hasPosition;
        ui.musicProgress = playback.hasPosition
            ? std::clamp(playback.positionSeconds / playback.durationSeconds,
                         0.0, 1.0)
            : 0.0;
    }
    if (!playback.hasPosition && !playback.hasDuration) return false;

    const std::string label =
        formatTime(playback.hasPosition ? playback.positionSeconds : 0.0) +
        "  /  " +
        (playback.hasDuration ? formatTime(playback.durationSeconds) : "--:--");
    replaceText(ui.musicNowPlayingTimes, ui, ui.footerFont,
                label, {155,177,215,255}, displayedTimes_);
    return true;
}

void MusicPlaybackController::stopAndRemember(UI& ui) {
    const int playlistIndex = workflow_.currentPlaylistIndex();
    const int trackIndex = workflow_.currentTrackIndex();
    if (ui.mediaBrowser && playlistIndex >= 0 && trackIndex >= 0) {
        ui.mediaBrowser->music.selectedRow = playlistIndex;
        ui.mediaBrowser->musicPlaylistIndex = playlistIndex;
        ui.mediaBrowser->musicTracks.selectedRow = trackIndex;
        ui.mediaBrowser->musicTracks.scrollOffset = std::max(0, trackIndex - 7);
    }
    workflow_.stop();
}

int MusicPlaybackController::resumeTrackIndex(int playlistIndex) const {
    return workflow_.resumeTrackIndex(playlistIndex);
}

int MusicPlaybackController::currentPlaylistIndex() const {
    return workflow_.currentPlaylistIndex();
}

int MusicPlaybackController::currentTrackIndex() const {
    return workflow_.currentTrackIndex();
}

void MusicPlaybackController::setPlaybackOptions(
    bool shuffle, bool repeatPlaylist) {
    workflow_.setPlaybackOptions(shuffle, repeatPlaylist);
}

bool MusicPlaybackController::playing() const { return workflow_.playing(); }
bool MusicPlaybackController::paused() const { return workflow_.paused(); }

KiddosNavigation::Screen MusicPlaybackController::closeIfPlaybackEnded(
    KiddosNavigation::Screen currentScreen) const {
    if (currentScreen == KiddosNavigation::NowPlaying &&
        !workflow_.playing() && !workflow_.paused())
        return KiddosNavigation::Home;
    return currentScreen;
}

} // namespace KiddosApp
