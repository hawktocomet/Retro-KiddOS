// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>
#include <vector>

namespace KiddosMultiplayer {

struct GameDefinition {
    std::string id;
    std::string title;
    std::string platform;
    std::string romPath;
    std::string corePath;
};

struct InstalledGame {
    std::string gameId;
    std::string romSha256;
    std::string coreSha256;
};

struct DeviceInventory {
    std::string deviceId;
    std::vector<InstalledGame> games;
};

const std::vector<GameDefinition>& catalog();

std::vector<GameDefinition> resolveSharedGames(
    const std::vector<DeviceInventory>& inventories);

} // namespace KiddosMultiplayer
