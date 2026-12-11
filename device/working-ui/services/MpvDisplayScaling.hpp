// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "DisplayScaling.hpp"

namespace KiddosServices {

struct MpvDisplayScalingProperties {
    double aspectOverride;
    double panscan;
    const char* aspectOverrideArgument;
    const char* panscanArgument;
};

inline constexpr MpvDisplayScalingProperties mpvDisplayScalingProperties(
    KiddosDisplay::Scaling scaling) {
    return scaling == KiddosDisplay::Scaling::Stretch
        ? MpvDisplayScalingProperties{1.0, 0.0, "1.0", "0"}
        : MpvDisplayScalingProperties{-1.0, 0.0, "-1", "0"};
}

} // namespace KiddosServices
