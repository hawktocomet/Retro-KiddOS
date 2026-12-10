// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MediaPlaybackWorkflow.hpp"

#include "MovieCatalog.hpp"
#include "MovieLauncher.hpp"
#include "TVShowCatalog.hpp"
#include "TVShowLauncher.hpp"
#include "../navigation/LibraryGrid.hpp"

#include <array>
#include <cstddef>

namespace KiddosServices {
namespace {

template <typename Items, typename IsOccupied>
int moveSelection(int selectedIndex, int delta,
                  const Items& items, IsOccupied isOccupied) {
    std::array<bool, 4> occupied{};
    for (int i = 0; i < 4 && i < static_cast<int>(items.size()); ++i)
        occupied[static_cast<std::size_t>(i)] =
            isOccupied(items[static_cast<std::size_t>(i)]);

    return KiddosUI::LibraryGrid::movedSelection(
        occupied, selectedIndex, delta);
}

} // namespace

int MediaPlaybackWorkflow::moveMovieSelection(
    int selectedIndex, int delta) const {
    return moveSelection(selectedIndex, delta, movies(),
        [](const Movie& movie) { return !movie.path.empty(); });
}

int MediaPlaybackWorkflow::moveTVSelection(
    int selectedIndex, int delta) const {
    return moveSelection(selectedIndex, delta, tvShows(),
        [](const TVShow& show) { return !show.directory.empty(); });
}

bool MediaPlaybackWorkflow::hasMovie(int selectedIndex) const {
    return selectedIndex >= 0 &&
        selectedIndex < static_cast<int>(movies().size()) &&
        !movies()[static_cast<std::size_t>(selectedIndex)].path.empty();
}

bool MediaPlaybackWorkflow::hasTVShow(int selectedIndex) const {
    return selectedIndex >= 0 &&
        selectedIndex < static_cast<int>(tvShows().size()) &&
        !tvShows()[static_cast<std::size_t>(selectedIndex)].directory.empty();
}

bool MediaPlaybackWorkflow::launchMovie(
    int selectedIndex, KiddosControl::HardwareControlChannel& controls,
    KiddosInput::SelectHoldMonitor& selectHold) const {
    if (!hasMovie(selectedIndex))
        return false;

    return KiddosServices::launchMovie(
        movies()[static_cast<std::size_t>(selectedIndex)], controls,
        selectHold);
}

bool MediaPlaybackWorkflow::launchTVShow(
    int selectedIndex, KiddosControl::HardwareControlChannel& controls,
    KiddosInput::SelectHoldMonitor& selectHold) const {
    if (!hasTVShow(selectedIndex))
        return false;

    return KiddosServices::launchTVShow(
        tvShows()[static_cast<std::size_t>(selectedIndex)], controls,
        selectHold);
}

} // namespace KiddosServices
