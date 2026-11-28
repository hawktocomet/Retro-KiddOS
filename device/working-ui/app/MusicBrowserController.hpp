// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../screens/ScreenState.hpp"

#include <vector>

namespace KiddosApp {

class MusicBrowserController {
public:
    void movePlaylistSelection(
        KiddosScreens::MediaBrowserState& state,
        const std::vector<::KiddosMusicPlaylist>& playlists,
        int delta) const;

    void moveTrackSelection(
        KiddosScreens::MediaBrowserState& state,
        const std::vector<::KiddosMusicPlaylist>& playlists,
        int delta) const;

    bool openSelectedPlaylist(
        KiddosScreens::MediaBrowserState& state,
        const std::vector<::KiddosMusicPlaylist>& playlists) const;

private:
    static void moveSelection(
        KiddosScreens::BrowserSelectionState& selection,
        int count,
        int delta);
};

} // namespace KiddosApp
