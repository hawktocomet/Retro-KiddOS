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

} // namespace KiddosUI
