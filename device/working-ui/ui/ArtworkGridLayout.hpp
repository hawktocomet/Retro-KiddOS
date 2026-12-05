// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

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
