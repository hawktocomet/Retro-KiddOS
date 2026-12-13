// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameplayViewportResolver.hpp"

#include "GameplayBezelCatalog.hpp"

#include <cmath>
#include <utility>

namespace KiddosGames {
namespace {

constexpr int kBezelCanvasWidth = 720;
constexpr int kBezelCanvasHeight = 720;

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
    GameplayViewportResolution& result, int canvasWidth, int canvasHeight,
    std::string_view themeName) {
    if (canvasWidth <= 0 || canvasHeight <= 0) return false;

    GameplayViewportResolution resolved;
    if (profile.bezelEnabled) {
        const auto* definition = findGameplayBezelForPlatform(
            platform, false);
        if (!definition || definition->x < 0 || definition->y < 0 ||
            definition->width <= 0 || definition->height <= 0 ||
            definition->x > kBezelCanvasWidth - definition->width ||
            definition->y > kBezelCanvasHeight - definition->height)
            return false;

        const double scaleX = static_cast<double>(canvasWidth) /
                              kBezelCanvasWidth;
        const double scaleY = static_cast<double>(canvasHeight) /
                              kBezelCanvasHeight;
        resolved.viewport = {
            static_cast<int>(std::lround(definition->x * scaleX)),
            static_cast<int>(std::lround(definition->y * scaleY)),
            static_cast<int>(std::lround(definition->width * scaleX)),
            static_cast<int>(std::lround(definition->height * scaleY))};
        if (!insideCanvas(resolved.viewport, canvasWidth, canvasHeight))
            return false;
        if (platform == "arcade" &&
            profile.screenScaling == KiddosDisplay::Scaling::Stretch) {
            // Stretch deliberately fills the manifest opening.
            resolved.preserveAspectRatio = false;
        } else {
            resolved.preserveAspectRatio = true;
            resolved.aspectFitShader = platform == "arcade";
        }
        resolved.bezelApplied = true;
        resolved.bezelAssetName = std::string(
            findGameplayBezelAssetForTheme(*definition, themeName));
        resolved.bezelSourceAssetName = std::string(
            findGameplayBezelSourceAssetForTheme(*definition, themeName));
        result = std::move(resolved);
        return true;
    }

    if (profile.screenScaling == KiddosDisplay::Scaling::Stretch) {
        resolved.viewport = {0, 0, canvasWidth, canvasHeight};
        resolved.preserveAspectRatio = false;
        result = std::move(resolved);
        return true;
    }

    if (platform == "arcade") {
        // FBNeo reports each game's geometry, including portrait titles, to
        // RetroArch. A global Arcade ratio would stretch one orientation or
        // require the removed household-wide orientation selector.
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
