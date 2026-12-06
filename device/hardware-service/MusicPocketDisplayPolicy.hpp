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

template <typename WriteHardwareBrightness, typename WriteLogicalBrightness>
void applyMusicScreenTimeoutAction(
    MusicScreenTimeoutPolicy::Action action, bool pocketed,
    int brightnessPercent, WriteHardwareBrightness&& writeHardwareBrightness,
    WriteLogicalBrightness&& writeLogicalBrightness) {
    if (pocketed)
        return;

    if (action == MusicScreenTimeoutPolicy::Action::TurnScreenOff) {
        writeHardwareBrightness(1, "music inactivity timeout");
    } else if (action == MusicScreenTimeoutPolicy::Action::TurnScreenOn) {
        writeLogicalBrightness(brightnessPercent, "music screen wake/restore");
    }
}

inline bool mayWriteBrightnessForLimitChange(bool pocketed,
                                             bool timeoutScreenOff) noexcept {
    return !pocketed && !timeoutScreenOff;
}

}  // namespace kiddos
