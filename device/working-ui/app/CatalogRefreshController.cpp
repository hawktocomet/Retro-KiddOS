// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "CatalogRefreshController.hpp"

#include "../services/GameCatalog.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/TVShowCatalog.hpp"

#include <cstdio>
#include <sys/stat.h>
#include <utility>

namespace KiddosApp {

CatalogRefreshController::CatalogRefreshController(
    std::string slotsPath, std::uint32_t initialTick)
    : slotsPath_(std::move(slotsPath)), lastPoll_(initialTick) {
    haveSlotsStat_ = stat(slotsPath_.c_str(), &lastSlotsStat_) == 0;
}

bool CatalogRefreshController::poll(std::uint32_t now) {
    // Unsigned subtraction preserves the interval across tick-counter wrap.
    if (now - lastPoll_ < 1000)
        return false;

    lastPoll_ = now;

    struct stat currentSlotsStat {};
    if (stat(slotsPath_.c_str(), &currentSlotsStat) != 0)
        return false;

    const bool changed =
        !haveSlotsStat_ ||
        currentSlotsStat.st_ino != lastSlotsStat_.st_ino ||
        currentSlotsStat.st_mtim.tv_sec != lastSlotsStat_.st_mtim.tv_sec ||
        currentSlotsStat.st_mtim.tv_nsec != lastSlotsStat_.st_mtim.tv_nsec;

    if (!changed)
        return false;

    if (!KiddosServices::loadGameSlots() ||
        !KiddosServices::loadMovies() ||
        !KiddosServices::loadMusic() ||
        !KiddosServices::loadTVShows()) {
        std::fprintf(stderr,
            "KiddOS: changed catalog could not be loaded; will retry.\n");
        return false;
    }

    // Only accept the new file version after every catalog loaded.
    lastSlotsStat_ = currentSlotsStat;
    haveSlotsStat_ = true;
    return true;
}

} // namespace KiddosApp
