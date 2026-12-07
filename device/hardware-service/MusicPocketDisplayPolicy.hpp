// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MusicScreenTimeoutPolicy.hpp"

namespace kiddos {

template <typename SetBacklightPower>
bool requestMusicPocketDisplayOff(SetBacklightPower&& setBacklightPower) {
    // The saved logical brightness remains in service state. Do not issue a
    // brightness write after requesting power-off; that was part of the
    // failing Pocket Mode path observed on Blue.
    return setBacklightPower(4, "music Pocket Mode");
}

template <typename WriteHardwareBrightness, typename SetBacklightPower,
          typename WriteLogicalBrightness>
bool applyMusicScreenTimeoutAction(
    MusicScreenTimeoutPolicy::Action action, bool pocketed,
    int brightnessPercent, WriteHardwareBrightness&& writeHardwareBrightness,
    SetBacklightPower&& setBacklightPower,
    WriteLogicalBrightness&& writeLogicalBrightness) {
    using Action = MusicScreenTimeoutPolicy::Action;
    if (pocketed && action != Action::TurnScreenOn)
        return true;

    if (action == Action::DimScreen)
        return writeHardwareBrightness(1, "music inactivity dim");
    if (action == Action::TurnScreenOff)
        return setBacklightPower(4, "music inactivity Pocket Mode");
    if (action == Action::TurnScreenOn) {
        if (!writeLogicalBrightness(brightnessPercent,
                                    "music screen wake/restore"))
            return false;
        return setBacklightPower(0, "music screen wake/restore");
    }
    return true;
}

inline bool mayWriteBrightnessForLimitChange(bool pocketed,
                                             bool timeoutScreenSuppressed) noexcept {
    return !pocketed && !timeoutScreenSuppressed;
}

}  // namespace kiddos
