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

enum class PlayMode { Direct = 0, Choose = 1 };
enum class ItemOrder { Alphabetical = 0, Manual = 1 };

struct Experience {
    std::array<PlayMode, 4> modes{};
    std::array<std::vector<std::string>, 4> approvedItems{};
    // Parent approval is independent of playback mode. New imports are absent
    // from this set until a parent approves them.
    std::array<std::vector<std::string>, 4> contentApproved{};
    std::array<ItemOrder, 4> itemOrder{};
    bool musicShuffle = false;
    bool musicRepeatPlaylist = true;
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
                             bool* migrated = nullptr);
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

} // namespace KiddosLibrary
