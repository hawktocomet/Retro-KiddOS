// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameplayViewportResolver.hpp"

#include <cmath>
#include <utility>

namespace KiddosGames {
namespace {

bool nativeAspect(std::string_view platform, double& aspect) {
    if (platform == "gb" || platform == "gbc") aspect = 10.0 / 9.0;
    else if (platform == "gba") aspect = 3.0 / 2.0;
    else if (platform == "ngp" || platform == "ngpc") aspect = 160.0 / 152.0;
    else if (platform == "nes" || platform == "snes" ||
             platform == "genesis" || platform == "mastersystem")
        aspect = 4.0 / 3.0;
    else
        return false;
    return true;
}

bool insideCanvas(const GameViewport& viewport, int width, int height) {
    return width > 0 && height > 0 && viewport.x >= 0 && viewport.y >= 0 &&
        viewport.width > 0 && viewport.height > 0 &&
        viewport.x <= width - viewport.width &&
        viewport.y <= height - viewport.height;
}

GameViewport fitAspect(double aspect, int width, int height) {
    const auto viewport = KiddosDisplay::resolveScaling(
        KiddosDisplay::Scaling::Fit, aspect, width, height);
    return {viewport.x, viewport.y, viewport.width, viewport.height};
}

} // namespace

bool resolveGameplayViewport(
    std::string_view platform, const GameDisplayProfile& profile,
    GameplayViewportResolution& result, int canvasWidth, int canvasHeight) {
    if (canvasWidth <= 0 || canvasHeight <= 0) return false;

    GameplayViewportResolution resolved;
    if (profile.screenScaling == KiddosDisplay::Scaling::Stretch) {
        resolved.viewport = {0, 0, canvasWidth, canvasHeight};
        resolved.preserveAspectRatio = false;
        result = std::move(resolved);
        return true;
    }

    if (platform == "arcade") {
        resolved.viewport = {0, 0, canvasWidth, canvasHeight};
        resolved.preserveAspectRatio = true;
        resolved.coreProvidedAspectRatio = true;
        result = std::move(resolved);
        return true;
    }

    double aspect = 0.0;
    if (!nativeAspect(platform, aspect) ||
        !std::isfinite(aspect) || aspect <= 0.0)
        return false;
    resolved.viewport = fitAspect(aspect, canvasWidth, canvasHeight);
    resolved.preserveAspectRatio = true;
    if (!insideCanvas(resolved.viewport, canvasWidth, canvasHeight))
        return false;
    result = std::move(resolved);
    return true;
}

} // namespace KiddosGames
