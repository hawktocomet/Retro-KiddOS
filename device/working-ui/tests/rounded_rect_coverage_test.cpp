// SPDX-License-Identifier: GPL-3.0-or-later

#include "../ui/RoundedRectCoverage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

static bool referenceContains(float px, float py,
                              float x, float y, float w, float h,
                              float radius) {
    const float qx = std::fabs(px - (x + w * 0.5f)) -
                     (w * 0.5f - radius);
    const float qy = std::fabs(py - (y + h * 0.5f)) -
                     (h * 0.5f - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    const float distance = std::min(std::max(qx, qy), 0.0f) +
                           std::sqrt(ox * ox + oy * oy);
    return distance <= radius;
}

int main() {
    constexpr int width = 358;
    constexpr int height = 320;
    constexpr int samples = 4;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int oldCoverage = 0;
            int newCoverage = 0;
            for (int sy = 0; sy < samples; ++sy) {
                for (int sx = 0; sx < samples; ++sx) {
                    const float px = x + (sx + 0.5f) / samples;
                    const float py = y + (sy + 0.5f) / samples;
                    const bool oldBorder =
                        referenceContains(px, py, 0, 0, 358, 320, 26) &&
                        !referenceContains(px, py, 10, 10, 338, 300, 16);
                    const bool newBorder =
                        KiddosUI::roundedRectContains(
                            px, py, 0, 0, 358, 320, 26) &&
                        !KiddosUI::roundedRectContains(
                            px, py, 10, 10, 338, 300, 16);
                    oldCoverage += oldBorder ? 1 : 0;
                    newCoverage += newBorder ? 1 : 0;
                }
            }
            if (oldCoverage != newCoverage) {
                std::fprintf(stderr,
                    "coverage differs at %d,%d: %d != %d\n",
                    x, y, oldCoverage, newCoverage);
                return 1;
            }
        }
    }
    std::puts("PASS: squared rounded-rectangle coverage matches the prior raster exactly");
    return 0;
}
