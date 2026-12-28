/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#include "MusicPlaybackController.hpp"

#include "../services/MusicWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicArtworkResolver.hpp"
#include "../services/MusicMetadataReader.hpp"
#include "../screens/MusicTrackListLayout.hpp"
#include "../screens/MusicTransportLayout.hpp"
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

std::string fitUtf8Text(const std::string& source, TTF_Font* font,
                        int maximumWidth) {
    if (source.empty() || !font || maximumWidth <= 0) return source;
    const auto widthOf = [&](const std::string& value) {
        int width = 0;
        if (TTF_SizeUTF8(font, value.c_str(), &width, nullptr) != 0)
            return maximumWidth + 1;
        return width;
    };
    if (widthOf(source) <= maximumWidth) return source;

    std::string shortened = source;
    while (!shortened.empty()) {
        std::size_t cut = shortened.size() - 1;
        while (cut > 0 &&
               (static_cast<unsigned char>(shortened[cut]) & 0xC0) == 0x80)
            --cut;
        shortened.resize(cut);
        const std::string candidate = shortened + "...";
        if (widthOf(candidate) <= maximumWidth) return candidate;
    }
    return "...";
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
    if (ui.themedMusicResources != ui.themeIndex) {
        ui.themedMusicResources = ui.themeIndex;
        displayedTitle_.clear();
        displayedArtist_.clear();
        displayedElapsed_.clear();
        displayedDuration_.clear();
        displayedCount_.clear();
    }
    const auto* playlist = workflow_.currentPlaylist();
    const auto* track = workflow_.currentTrack();
    if (!playlist || !track) return false;
    ui.musicCurrentTrackIndex = workflow_.currentTrackIndex();

    if (updateArtwork) {
        const std::string artwork = KiddosServices::resolveMusicTrackArtwork(
            *track, playlist->artwork);
        if (!loadMusicArtwork(ui, artwork) &&
            artwork != playlist->artwork)
            (void)loadMusicArtwork(ui, playlist->artwork);
    }
    ui.musicShuffleEnabled = workflow_.shuffleEnabled();
    ui.musicStoryMode = workflow_.storyMode();

    const auto localMeta = KiddosServices::readMusicMetadata(track->path);
    const bool useLocalMetaTitle = !workflow_.storyMode() &&
        !localMeta.title.empty() &&
        localMeta.title.find('_') == std::string::npos;
    const std::string title = useLocalMetaTitle
        ? localMeta.title
        : (track->title.empty() ? "Unknown track" : track->title);
    replaceText(ui.musicNowPlayingTitle, ui, ui.musicTitleFont,
                fitUtf8Text(title, ui.musicTitleFont,
                    KiddosUI::MusicTransportLayout::titleWidth),
                ui.palette.text, displayedTitle_);

    char count[48];
    std::snprintf(count, sizeof(count), "TRACK %02d OF %02zu",
                  workflow_.currentTrackIndex() + 1, playlist->tracks.size());
    replaceText(ui.musicNowPlayingCount, ui, ui.footerFont,
                count, ui.palette.muted, displayedCount_);
    updateProgress(ui);
    return true;
}

bool MusicPlaybackController::playPlaylist(
    UI& ui, int playlistIndex,
    KiddosScreens::MediaBrowserState& state) {
    if (!workflow_.resumePlaylist(playlistIndex)) return false;
    const int trackIndex = workflow_.currentTrackIndex();
    if (!refreshResources(ui, true)) return false;
    state.music.selectedRow = playlistIndex;
    state.musicPlaylistIndex = playlistIndex;
    state.musicTracks.selectedRow = trackIndex;
    if (playlistIndex >= 0 && playlistIndex < static_cast<int>(
            KiddosServices::musicPlaylists().size()))
        KiddosUI::keepMusicTrackVisible(trackIndex, static_cast<int>(
            KiddosServices::musicPlaylists()[static_cast<std::size_t>(playlistIndex)]
                .tracks.size()), state.musicTracks.scrollOffset);
    return true;
}

bool MusicPlaybackController::playSelectedTrack(
    UI& ui, int playlistIndex, int trackIndex) {
    if (!workflow_.playTrack(playlistIndex, trackIndex)) return false;
    return refreshResources(ui, true);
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

bool MusicPlaybackController::seekRelative(UI& ui, double seconds) {
    if (!workflow_.seekRelative(seconds)) return false;
    (void)updateProgress(ui);
    return true;
}

bool MusicPlaybackController::toggleShuffle() { return workflow_.toggleShuffle(); }

bool MusicPlaybackController::updateProgress(UI& ui) {
    if (ui.themedMusicResources != ui.themeIndex) {
        ui.themedMusicResources = ui.themeIndex;
        displayedTitle_.clear();
        displayedArtist_.clear();
        displayedElapsed_.clear();
        displayedDuration_.clear();
        displayedCount_.clear();
    }
    workflow_.updatePlaybackState();
    const auto& playback = workflow_.playbackState();
    const auto* track = workflow_.currentTrack();
    ui.musicCurrentTrackIndex = workflow_.currentTrackIndex();
    if (track) {
        const bool useEmbeddedTitle = !workflow_.storyMode() &&
            !playback.trackTitle.empty() &&
            playback.trackTitle.find('_') == std::string::npos;
        const std::string title = useEmbeddedTitle
            ? playback.trackTitle : track->title;
        const std::string displayTitle = title.empty()
            ? "Unknown track" : title;
        replaceText(ui.musicNowPlayingTitle, ui, ui.musicTitleFont,
                    fitUtf8Text(displayTitle, ui.musicTitleFont,
                        KiddosUI::MusicTransportLayout::titleWidth),
                    ui.palette.text, displayedTitle_);
    }
    std::string metadata = playback.artist;
    if (!metadata.empty() && !playback.album.empty())
        metadata += "  /  ";
    if (!playback.album.empty()) metadata += playback.album;
    if (metadata.empty()) metadata = "Unknown artist";
    replaceText(ui.musicNowPlayingArtist, ui, ui.footerFont,
                fitUtf8Text(metadata, ui.footerFont, 600),
                ui.palette.muted, displayedArtist_);
    ui.musicProgressKnown = false;
    ui.musicProgress = 0.0;
    if (playback.hasDuration && playback.durationSeconds > 0.0) {
        ui.musicProgressKnown = playback.hasPosition;
        ui.musicProgress = playback.hasPosition
            ? std::clamp(playback.positionSeconds / playback.durationSeconds,
                         0.0, 1.0)
            : 0.0;
    }
    const std::string elapsed = playback.hasPosition
        ? formatTime(playback.positionSeconds) : "--:--";
    const std::string duration = playback.hasDuration
        ? formatTime(playback.durationSeconds) : "--:--";
    replaceText(ui.musicNowPlayingElapsed, ui, ui.footerFont,
                elapsed, ui.palette.muted, displayedElapsed_);
    replaceText(ui.musicNowPlayingDuration, ui, ui.footerFont,
                duration, ui.palette.muted, displayedDuration_);
    return playback.hasPosition || playback.hasDuration;
}

bool MusicPlaybackController::checkpointProgress() {
    return workflow_.checkpointProgress();
}

void MusicPlaybackController::stopAndRemember(UI& ui) {
    const int playlistIndex = workflow_.currentPlaylistIndex();
    const int trackIndex = workflow_.currentTrackIndex();
    if (ui.mediaBrowser && playlistIndex >= 0 && trackIndex >= 0) {
        ui.mediaBrowser->music.selectedRow = playlistIndex;
        ui.mediaBrowser->musicPlaylistIndex = playlistIndex;
        ui.mediaBrowser->musicTracks.selectedRow = trackIndex;
        const auto& playlists = KiddosServices::musicPlaylists();
        if (playlistIndex < static_cast<int>(playlists.size()))
            KiddosUI::keepMusicTrackVisible(trackIndex, static_cast<int>(
                playlists[static_cast<std::size_t>(playlistIndex)].tracks.size()),
                ui.mediaBrowser->musicTracks.scrollOffset);
    }
    workflow_.stop();
}

int MusicPlaybackController::currentPlaylistIndex() const {
    return workflow_.currentPlaylistIndex();
}

int MusicPlaybackController::currentTrackIndex() const {
    return workflow_.currentTrackIndex();
}

void MusicPlaybackController::setLegacyPlaybackDefaults(bool shuffle) {
    workflow_.setLegacyPlaybackDefaults(shuffle);
}

bool MusicPlaybackController::shuffleEnabled() const {
    return workflow_.shuffleEnabled();
}

bool MusicPlaybackController::storyMode() const {
    return workflow_.storyMode();
}

bool MusicPlaybackController::playing() const { return workflow_.playing(); }
bool MusicPlaybackController::paused() const { return workflow_.paused(); }

KiddosNavigation::Screen MusicPlaybackController::closeIfPlaybackEnded(
    KiddosNavigation::Screen currentScreen) const {
    if ((currentScreen == KiddosNavigation::NowPlaying ||
         currentScreen == KiddosNavigation::MusicPlaylist) &&
        !workflow_.playing() && !workflow_.paused())
        return KiddosNavigation::Home;
    return currentScreen;
}

} // namespace KiddosApp
