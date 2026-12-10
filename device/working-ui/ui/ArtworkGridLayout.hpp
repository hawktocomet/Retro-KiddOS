// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cstdint>

namespace KiddosUI {

struct ArtworkTileRect {
    int x;
    int y;
    int width;
    int height;
};

constexpr int kArtworkGridPageSize = 4;
constexpr int kArtworkGridWidth = 720;
constexpr int kArtworkGridHeight = 720;
constexpr std::uint32_t kArtworkPageTransitionMs = 130;
constexpr int kArtworkPageTransitionPixels = 56;

constexpr int artworkPageTransitionOffset(int direction,
                                          std::uint32_t startedAt,
                                          std::uint32_t now) {
    const std::uint32_t elapsed = now - startedAt;
    if ((direction != -1 && direction != 1) ||
        elapsed >= kArtworkPageTransitionMs)
        return 0;
    const int remaining = static_cast<int>(
        kArtworkPageTransitionMs - elapsed);
    return direction * kArtworkPageTransitionPixels * remaining /
        static_cast<int>(kArtworkPageTransitionMs);
}

constexpr ArtworkTileRect artworkGridTileRect(int cell) {
    switch (cell) {
        case 0: return {16, 92, 338, 300};
        case 1: return {366, 92, 338, 300};
        case 2: return {16, 404, 338, 300};
        case 3: return {366, 404, 338, 300};
        default: return {0, 0, 0, 0};
    }
}

constexpr ArtworkTileRect artworkContainRect(const ArtworkTileRect& tile,
                                             int sourceWidth,
                                             int sourceHeight) {
    if (tile.width <= 0 || tile.height <= 0 ||
        sourceWidth <= 0 || sourceHeight <= 0)
        return {tile.x, tile.y, 0, 0};
    const bool constrainedByWidth =
        static_cast<long long>(tile.width) * sourceHeight <=
        static_cast<long long>(tile.height) * sourceWidth;
    const int width = constrainedByWidth
        ? tile.width
        : static_cast<int>(static_cast<long long>(sourceWidth) *
                           tile.height / sourceHeight);
    const int height = constrainedByWidth
        ? static_cast<int>(static_cast<long long>(sourceHeight) *
                           tile.width / sourceWidth)
        : tile.height;
    return {tile.x + (tile.width - width) / 2,
            tile.y + (tile.height - height) / 2,
            width, height};
}

// Shared Home tile badge geometry. Keep collection icons at the same
// bottom-right inset and size as Direct Play Home tiles.
constexpr ArtworkTileRect artworkCategoryBadgeRect(
    const ArtworkTileRect& tile) {
    return {tile.x + tile.width - 80,
            tile.y + tile.height - 80, 68, 68};
}

constexpr ArtworkTileRect artworkCategoryIconRect(
    const ArtworkTileRect& tile) {
    const auto badge = artworkCategoryBadgeRect(tile);
    return {badge.x + 10, badge.y + 10, 48, 48};
}

} // namespace KiddosUI
