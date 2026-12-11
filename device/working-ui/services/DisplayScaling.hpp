// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <algorithm>
#include <cmath>

namespace KiddosDisplay {

enum class Scaling { Fit, Stretch };

struct Viewport {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

inline const char* scalingName(Scaling scaling) {
    return scaling == Scaling::Stretch ? "Stretch" : "Fit";
}

// Fit uses the largest centered rectangle with the source's proportions.
// Stretch fills the output canvas; neither mode crops content.
inline Viewport resolveScaling(Scaling scaling, double sourceAspect,
                               int canvasWidth, int canvasHeight) {
    if (canvasWidth <= 0 || canvasHeight <= 0 ||
        !std::isfinite(sourceAspect) || sourceAspect <= 0.0)
        return {};
    if (scaling == Scaling::Stretch)
        return {0, 0, canvasWidth, canvasHeight};

    Viewport result;
    if (static_cast<double>(canvasWidth) / canvasHeight > sourceAspect) {
        result.height = canvasHeight;
        result.width = std::clamp(
            static_cast<int>(std::lround(canvasHeight * sourceAspect)),
            1, canvasWidth);
    } else {
        result.width = canvasWidth;
        result.height = std::clamp(
            static_cast<int>(std::lround(canvasWidth / sourceAspect)),
            1, canvasHeight);
    }
    result.x = (canvasWidth - result.width) / 2;
    result.y = (canvasHeight - result.height) / 2;
    return result;
}

} // namespace KiddosDisplay
