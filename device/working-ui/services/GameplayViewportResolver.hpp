// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "GameDisplayProfileStore.hpp"

#include <string>
#include <string_view>

namespace KiddosGames {

struct GameViewport {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

struct GameplayViewportResolution {
    GameViewport viewport;
    bool preserveAspectRatio = false;
    // Arcade cores report each title's display geometry at runtime. In Fit
    // mode the launcher must use RetroArch's Core Provided aspect ratio
    // instead of imposing one global Arcade orientation.
    bool coreProvidedAspectRatio = false;
    // Arcade bezel openings have a fixed viewport ratio while arcade titles
    // can report different native ratios. This pass fits OriginalAspect
    // inside that viewport before the selected screen effect is applied.
    bool aspectFitShader = false;
    bool bezelApplied = false;
    std::string bezelAssetName;
    std::string bezelSourceAssetName;
};

// Resolve one display profile for both the RetroArch launch configuration and
// Parent Mode preview. Manifest bezel openings are scaled from their native
// 720x720 catalog canvas when a smaller preview canvas is requested.
bool resolveGameplayViewport(
    std::string_view platform,
    const GameDisplayProfile& profile,
    GameplayViewportResolution& result,
    int canvasWidth = 720,
    int canvasHeight = 720,
    std::string_view themeName = "Blue");

} // namespace KiddosGames
