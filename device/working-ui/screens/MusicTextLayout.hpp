// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace KiddosUI {

struct TextRegion {
    int x;
    int y;
    int width;
    int height;
};

struct FittedTextRect {
    int x;
    int y;
    int width;
    int height;
};

// Center rendered text inside a reserved region. This also handles font
// metrics that are taller than expected without allowing adjacent rows to
// collide.
inline FittedTextRect fitTextToRegion(int sourceWidth, int sourceHeight,
                                      TextRegion region) {
    if (sourceWidth <= 0 || sourceHeight <= 0 ||
        region.width <= 0 || region.height <= 0)
        return {region.x, region.y, 0, 0};

    const double scale = std::min({
        1.0,
        static_cast<double>(region.width) / sourceWidth,
        static_cast<double>(region.height) / sourceHeight
    });
    const int width = std::max(1, static_cast<int>(sourceWidth * scale));
    const int height = std::max(1, static_cast<int>(sourceHeight * scale));
    return {region.x + (region.width - width) / 2,
            region.y + (region.height - height) / 2,
            width, height};
}

} // namespace KiddosUI
