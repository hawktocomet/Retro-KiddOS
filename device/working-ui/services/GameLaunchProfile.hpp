// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "GameAssistanceStore.hpp"
#include "GameDisplayProfileStore.hpp"
#include "GameProgressStore.hpp"
#include "GameplayViewportResolver.hpp"

#include <string>

namespace KiddosGames {

// Returns the per-launch RetroArch config with every KiddOS-managed key
// present exactly once, so the safety overlay cannot shadow runtime values.
std::string buildRuntimeProfileConfig(
    const std::string& baseProfile,
    const ProgressLaunch& progress,
    const AssistanceLaunch& assistance,
    const GameDisplayProfile* displayProfile = nullptr,
    const std::string& coreOptionsPath = {},
    const std::string& overlayConfigPath = {},
    const std::string& joypadAutoconfigDir = "/storage/joypads",
    const GameplayViewportResolution* viewport = nullptr);

} // namespace KiddosGames
