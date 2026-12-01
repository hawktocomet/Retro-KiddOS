// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerInventory.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

} // namespace

int main() {
    const auto tempRoot = std::filesystem::temp_directory_path() /
        ("kiddos-multiplayer-inventory-" + std::to_string(getpid()));

    std::filesystem::create_directories(tempRoot);

    const auto rom = tempRoot / "test-rom.zip";
    const auto core = tempRoot / "test-core.so";
    const auto missing = tempRoot / "missing.zip";

    {
        std::ofstream file(rom);
        file << "test rom contents";
    }
    {
        std::ofstream file(core);
        file << "test core contents";
    }

    const std::vector<GameDefinition> definitions = {
        {"installed", "Installed Game", "arcade",
         rom.string(), core.string()},
        {"missing", "Missing Game", "arcade",
         missing.string(), core.string()}
    };

    const auto inventory = scanInventory("RPPBLUE", definitions);

    check(inventory.deviceId == "RPPBLUE",
          "inventory records the device ID");
    check(inventory.games.size() == 1,
          "inventory excludes games with missing files");
    check(inventory.games[0].gameId == "installed",
          "inventory includes the installed game");
    check(inventory.games[0].romSha256.size() == 64,
          "inventory records a 64-character ROM SHA256");
    check(inventory.games[0].coreSha256.size() == 64,
          "inventory records a 64-character core SHA256");

    const auto secondScan = scanInventory("RPPBLUE", definitions);
    check(secondScan.games.size() == 1,
          "repeat scan finds the same installed game");
    check(secondScan.games[0].romSha256 == inventory.games[0].romSha256,
          "repeat scan produces a stable ROM fingerprint");
    check(secondScan.games[0].coreSha256 == inventory.games[0].coreSha256,
          "repeat scan produces a stable core fingerprint");

    std::filesystem::remove_all(tempRoot);

    return failures == 0 ? 0 : 1;
}
