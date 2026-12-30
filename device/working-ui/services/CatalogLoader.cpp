// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "CatalogLoader.hpp"

#include "GameCatalog.hpp"
#include "LibraryData.hpp"
#include "MovieCatalog.hpp"
#include "MusicCatalog.hpp"
#include "TVShowCatalog.hpp"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace KiddosServices {
namespace {
constexpr const char* kRoot = "/storage/roms";
constexpr const char* kSlots = "/storage/.config/kiddos/slots.conf";
constexpr const char* kExperience = "/storage/.config/kiddos/experience.conf";
const std::vector<std::filesystem::path> kCoreRoots = {
    "/storage/cores", "/usr/lib/libretro"
};
}

bool loadAllCatalogs() {
    KiddosLibrary::CatalogItems items;
    if (!KiddosLibrary::loadConfiguredCatalogs(
            kRoot, kSlots, kExperience, items, kCoreRoots)) {
        std::fprintf(stderr,
            "KiddOS: unable to load configured media catalogs\n");
        return false;
    }
    return loadAllCatalogs(items);
}

bool loadAllCatalogs(const KiddosLibrary::CatalogItems& items) {
    const bool gamesLoaded = loadGameSlots(
        items[static_cast<std::size_t>(KiddosLibrary::Category::Games)]);
    const bool musicLoaded = loadMusic(
        items[static_cast<std::size_t>(KiddosLibrary::Category::Music)]);
    const bool moviesLoaded = loadMovies(
        items[static_cast<std::size_t>(KiddosLibrary::Category::Movies)]);
    const bool showsLoaded = loadTVShows(
        items[static_cast<std::size_t>(KiddosLibrary::Category::TVShows)]);
    return gamesLoaded && musicLoaded && moviesLoaded && showsLoaded;
}

} // namespace KiddosServices
