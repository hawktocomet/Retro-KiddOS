// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <array>

namespace KiddosUI {

struct MusicTransportLayout {
    static constexpr int titleX = 48;
    static constexpr int titleY = 528;
    static constexpr int titleWidth = 624;
    static constexpr int titleHeight = 33;
    static constexpr int artistX = 60;
    static constexpr int artistY = 562;
    static constexpr int artistWidth = 600;
    static constexpr int artistHeight = 23;
    static constexpr int countY = 588;
    static constexpr int progressY = 614;
    static constexpr int progressHeight = 8;
    static constexpr int elapsedY = 627;
    static constexpr int storySeekHintY = 622;
    static constexpr int centerY = 670;
    static constexpr int buttonSize = 42;
    static constexpr int glyphY = 695;
    static constexpr int glyphHeight = 20;
    static constexpr int textLineHeight = 22;
    // X, L, A, R, START: five evenly spaced music controls.
    static constexpr std::array<int, 5> controlCentersX = {
        90, 225, 360, 495, 630
    };
};

} // namespace KiddosUI
