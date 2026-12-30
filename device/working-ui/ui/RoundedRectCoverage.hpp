// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>
#include <cmath>

namespace KiddosUI {

inline bool roundedRectContains(float px, float py,
                                float x, float y, float w, float h,
                                float radius) {
    const float qx = std::fabs(px - (x + w * 0.5f)) -
                     (w * 0.5f - radius);
    const float qy = std::fabs(py - (y + h * 0.5f)) -
                     (h * 0.5f - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    const float interior = std::min(std::max(qx, qy), 0.0f);
    const float maximumDistance = radius - interior;

    // This is the same rounded-rectangle distance test without sqrt. Squaring
    // is valid because maximumDistance is nonnegative by construction.
    return ox * ox + oy * oy <= maximumDistance * maximumDistance;
}

} // namespace KiddosUI
