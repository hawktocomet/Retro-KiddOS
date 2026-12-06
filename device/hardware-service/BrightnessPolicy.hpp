// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>

namespace kiddos {

constexpr int kBrightnessStepPercent = 10;
constexpr int kBrightnessMinimumPercent = 10;
constexpr int kBrightnessMaximumPercent = 100;

inline int normalizeBrightness(int percent) noexcept {
    const int bounded = std::clamp(percent, kBrightnessMinimumPercent,
                                   kBrightnessMaximumPercent);
    const int rounded = ((bounded + kBrightnessStepPercent / 2) /
                         kBrightnessStepPercent) * kBrightnessStepPercent;
    return std::clamp(rounded, kBrightnessMinimumPercent,
                      kBrightnessMaximumPercent);
}

inline int clampBrightnessToMaximum(int percent, int maximumPercent) noexcept {
    const int current = normalizeBrightness(percent);
    const int maximum = normalizeBrightness(maximumPercent);
    return std::min(current, maximum);
}

inline int hardwareBrightnessToPercent(int value,
                                       int hardwareMaximum) noexcept {
    const int maximum = std::max(1, hardwareMaximum);
    const int bounded = std::clamp(value, 1, maximum);
    const int percent = (bounded * 100 + maximum / 2) / maximum;
    return normalizeBrightness(percent);
}

inline int brightnessPercentToHardware(int percent,
                                       int hardwareMaximum) noexcept {
    const int maximum = std::max(1, hardwareMaximum);
    const int logical = normalizeBrightness(percent);
    const int value = (maximum * logical + 50) / 100;
    return std::clamp(value, 1, maximum);
}

inline int adjustBrightness(int currentPercent,
                            unsigned int button) noexcept {
    const int current = normalizeBrightness(currentPercent);
    if (button == 16)
        return std::min(current + kBrightnessStepPercent,
                        kBrightnessMaximumPercent);
    if (button == 17)
        return std::max(current - kBrightnessStepPercent,
                        kBrightnessMinimumPercent);
    return current;
}

}  // namespace kiddos
