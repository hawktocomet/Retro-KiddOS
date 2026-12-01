// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerCatalog.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace KiddosMultiplayer {
namespace {

std::string normalizeHash(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
    return value;
}

const InstalledGame* findInstalled(
    const DeviceInventory& inventory,
    const std::string& gameId) {

    const InstalledGame* result = nullptr;

    for (const auto& game : inventory.games) {
        if (game.gameId != gameId) continue;
        if (result != nullptr) return nullptr;
        result = &game;
    }

    return result;
}

bool compatibleOnAllDevices(
    const std::string& gameId,
    const std::vector<DeviceInventory>& inventories) {

    std::string expectedRom;
    std::string expectedCore;

    for (const auto& inventory : inventories) {
        const InstalledGame* installed =
            findInstalled(inventory, gameId);

        if (installed == nullptr ||
            installed->romSha256.empty() ||
            installed->coreSha256.empty()) {
            return false;
        }

        const std::string rom = normalizeHash(installed->romSha256);
        const std::string core = normalizeHash(installed->coreSha256);

        if (expectedRom.empty()) {
            expectedRom = rom;
            expectedCore = core;
            continue;
        }

        if (rom != expectedRom || core != expectedCore) return false;
    }

    return true;
}

} // namespace

const std::vector<GameDefinition>& catalog() {
    static const std::vector<GameDefinition> games = {
        {
            "sailormn",
            "Sailor Moon",
            "arcade",
            "/storage/roms/arcade/sailormn.zip",
            "/usr/lib/libretro/fbneo_libretro.so"
        }
    };

    return games;
}

std::vector<GameDefinition> resolveSharedGames(
    const std::vector<DeviceInventory>& inventories) {

    std::vector<GameDefinition> shared;
    if (inventories.empty()) return shared;

    std::unordered_set<std::string> deviceIds;

    for (const auto& inventory : inventories) {
        if (inventory.deviceId.empty() ||
            !deviceIds.insert(inventory.deviceId).second) {
            return shared;
        }
    }

    for (const auto& game : catalog()) {
        if (compatibleOnAllDevices(game.id, inventories)) {
            shared.push_back(game);
        }
    }

    return shared;
}

} // namespace KiddosMultiplayer
