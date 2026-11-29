// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MusicBrowserController.hpp"

#include "../navigation/LibraryGrid.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace KiddosApp {

namespace {
constexpr int kVisibleRows = 8;
}

void MusicBrowserController::moveSelection(
    KiddosScreens::BrowserSelectionState& selection,
    int count,
    int delta) {
    if (count <= 0) {
        selection.selectedRow = 0;
        selection.scrollOffset = 0;
        return;
    }

    selection.selectedRow = std::clamp(
        selection.selectedRow + delta, 0, count - 1);

    if (selection.selectedRow < selection.scrollOffset)
        selection.scrollOffset = selection.selectedRow;

    if (selection.selectedRow >= selection.scrollOffset + kVisibleRows)
        selection.scrollOffset = selection.selectedRow - kVisibleRows + 1;

    selection.scrollOffset = std::clamp(
        selection.scrollOffset, 0, std::max(0, count - kVisibleRows));
}

void MusicBrowserController::movePlaylistSelection(
    KiddosScreens::MediaBrowserState& state,
    const std::vector<::KiddosMusicPlaylist>& playlists,
    int delta) const {
    std::array<bool, 4> occupied{};
    for (int i = 0; i < 4 && i < static_cast<int>(playlists.size()); ++i) {
        occupied[static_cast<std::size_t>(i)] =
            !playlists[static_cast<std::size_t>(i)].tracks.empty();
    }

    const bool selectionWasOccupied =
        state.music.selectedRow >= 0 &&
        state.music.selectedRow < 4 &&
        occupied[static_cast<std::size_t>(state.music.selectedRow)];

    state.music.selectedRow = KiddosUI::LibraryGrid::movedSelection(
        occupied, state.music.selectedRow,
        selectionWasOccupied ? delta : 0);
    state.music.scrollOffset = 0;
}

void MusicBrowserController::moveTrackSelection(
    KiddosScreens::MediaBrowserState& state,
    const std::vector<::KiddosMusicPlaylist>& playlists,
    int delta) const {
    int count = 0;
    const int index = state.musicPlaylistIndex;

    if (index >= 0 && index < static_cast<int>(playlists.size())) {
        count = static_cast<int>(
            playlists[static_cast<std::size_t>(index)].tracks.size());
    }

    moveSelection(state.musicTracks, count, delta);
}

bool MusicBrowserController::openSelectedPlaylist(
    KiddosScreens::MediaBrowserState& state,
    const std::vector<::KiddosMusicPlaylist>& playlists) const {
    const int index = state.music.selectedRow;

    if (index < 0 || index >= 4 ||
        index >= static_cast<int>(playlists.size()))
        return false;

    const int trackCount = static_cast<int>(
        playlists[static_cast<std::size_t>(index)].tracks.size());

    if (trackCount == 0)
        return false;

    const bool changingPlaylist = index != state.musicPlaylistIndex;
    state.musicPlaylistIndex = index;

    if (changingPlaylist) {
        state.musicTracks.selectedRow = 0;
        state.musicTracks.scrollOffset = 0;
    } else {
        state.musicTracks.selectedRow = std::clamp(
            state.musicTracks.selectedRow, 0, trackCount - 1);
        state.musicTracks.scrollOffset = std::clamp(
            state.musicTracks.scrollOffset, 0,
            std::max(0, trackCount - kVisibleRows));
    }

    return true;
}

} // namespace KiddosApp
