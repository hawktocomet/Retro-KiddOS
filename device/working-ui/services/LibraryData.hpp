// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace KiddosLibrary {
namespace fs = std::filesystem;

enum class Category { Games = 0, Movies = 1, Music = 2, TVShows = 3 };

struct Item {
    std::string title;
    std::string path;       // Absolute path resolved from the SD-card root.
    std::string artwork;
    std::vector<std::string> files; // Tracks or episodes, in playback order.
    std::string platform; // Runtime identifier for games.
    std::string platformGroup;
    std::string requiredCore;
};

using Slots = std::array<std::array<std::string, 4>, 4>;
using CatalogItems = std::array<std::vector<Item>, 4>;

enum class PlayMode { Direct = 0, Choose = 1 };

struct Experience {
    std::array<PlayMode, 4> modes{};
    // All valid installed content is available in Choose & Play. This list
    // stores only its presentation order; it is not an approval list.
    std::array<std::vector<std::string>, 4> collectionOrder{};
    bool musicShuffle = false;
};

std::vector<Item> discover(const fs::path& romRoot, Category category,
                           const std::vector<fs::path>& coreRoots = {});
bool loadSlots(const fs::path& configPath, Slots& slots);
bool saveSlots(const fs::path& configPath, const Slots& slots);
bool loadExperience(const fs::path& configPath, Experience& experience);
bool saveExperience(const fs::path& configPath,
                    const Experience& experience);
bool loadOrMigrateExperience(const fs::path& configPath,
                             const Slots& legacySlots,
                             Experience& experience,
                             bool* migrated = nullptr,
                             const std::array<std::vector<Item>, 4>* catalogs = nullptr,
                             const fs::path& romRoot = {});
bool assign(Slots& slots, Category category, std::size_t slot,
            const std::string& relativePath);
bool clear(Slots& slots, Category category, std::size_t slot);
std::array<const Item*, 4> resolveSlots(
    const fs::path& romRoot, const Slots& slots, Category category,
    const std::vector<Item>& items);
std::vector<Item> resolveExperience(
    const fs::path& romRoot, const Slots& slots,
    const Experience& experience, Category category,
    const std::vector<Item>& items);
bool loadConfiguredItems(const fs::path& romRoot,
                         const fs::path& slotsPath,
                         const fs::path& experiencePath,
                         Category category,
                         std::vector<Item>& items,
                         const std::vector<fs::path>& coreRoots = {});
bool loadConfiguredCatalogs(const fs::path& romRoot,
                            const fs::path& slotsPath,
                            const fs::path& experiencePath,
                            CatalogItems& items,
                            const std::vector<fs::path>& coreRoots = {});

} // namespace KiddosLibrary
