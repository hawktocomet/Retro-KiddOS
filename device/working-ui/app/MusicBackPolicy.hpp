// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../navigation/Navigation.hpp"

namespace KiddosApp {

enum class MusicBackDestination {
    Home,
    NowPlaying,
    MusicCollection
};

constexpr MusicBackDestination musicBackDestination(
    KiddosNavigation::Screen screen, bool trackListOpenedFromNowPlaying) {
    if (screen == KiddosNavigation::Screen::NowPlaying)
        return MusicBackDestination::Home;
    if (screen == KiddosNavigation::Screen::MusicPlaylist)
        return trackListOpenedFromNowPlaying
            ? MusicBackDestination::NowPlaying
            : MusicBackDestination::MusicCollection;
    return MusicBackDestination::Home;
}

} // namespace KiddosApp
