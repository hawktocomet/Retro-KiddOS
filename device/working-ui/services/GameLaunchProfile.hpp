// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "GameDisplayProfileStore.hpp"
#include "GameProgressStore.hpp"
#include "GameplayViewportResolver.hpp"

#include <filesystem>
#include <string>

namespace KiddosGames {

// Some games use cartridge RAM as part of the running game state.
bool blockSramOverwriteForGame(const std::string& platform,
                              const std::filesystem::path& rom);

// Returns the per-launch RetroArch config with every KiddOS-managed key
// present exactly once, so the safety overlay cannot shadow runtime values.
std::string buildRuntimeProfileConfig(
    const std::string& baseProfile,
    const ProgressLaunch& progress,
    const GameDisplayProfile* displayProfile = nullptr,
    const std::string& coreOptionsPath = {},
    const std::string& overlayConfigPath = {},
    const std::string& joypadAutoconfigDir = "/storage/joypads",
    const GameplayViewportResolution* viewport = nullptr,
    bool blockSramOverwrite = true);

} // namespace KiddosGames
