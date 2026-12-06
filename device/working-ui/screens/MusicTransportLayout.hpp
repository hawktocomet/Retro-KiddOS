// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <array>

namespace KiddosUI {

struct MusicTransportLayout {
    static constexpr int countY = 588;
    static constexpr int progressY = 614;
    static constexpr int progressHeight = 8;
    static constexpr int elapsedY = 627;
    static constexpr int optionY = 652;
    static constexpr int centerY = 663;
    static constexpr int buttonSize = 52;
    static constexpr int footerY = 694;
    static constexpr int textLineHeight = 22;
    static constexpr std::array<int, 3> transportCentersX = {278, 360, 442};
    static constexpr int shuffleCenterX = 126;
    static constexpr int repeatCenterX = 594;
};

} // namespace KiddosUI
