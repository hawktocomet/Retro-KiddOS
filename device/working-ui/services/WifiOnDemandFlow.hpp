// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

namespace KiddosServices {

enum class WifiPagePhase {
    Uninitialized,
    Initializing,
    Ready,
    Failed
};

enum class WifiToggleAction {
    StartAndEnable,
    QueueEnable,
    Enable,
    Disable
};

// An unavailable ConnMan reading is not a reason to discard a parent's
// request. It means startup must be started or allowed to finish first.
inline WifiToggleAction wifiToggleAction(WifiPagePhase phase,
                                         bool powerKnown,
                                         bool powered) {
    if (phase == WifiPagePhase::Initializing)
        return WifiToggleAction::QueueEnable;
    if (phase != WifiPagePhase::Ready || !powerKnown)
        return WifiToggleAction::StartAndEnable;
    return powered ? WifiToggleAction::Disable : WifiToggleAction::Enable;
}

// Keep the Home header and Parent Center power row on the same state text.
// An unknown reading before startup is the documented Off state; once a
// service transaction has begun, uncertainty is shown as a real error.
inline const char* wifiPowerDisplayLabel(WifiPagePhase phase,
                                         bool powerKnown,
                                         bool powered) {
    if (phase == WifiPagePhase::Initializing) return "Starting";
    if (phase == WifiPagePhase::Failed) return "Error";
    if (phase == WifiPagePhase::Ready && !powerKnown) return "Error";
    if (!powerKnown) return "Off";
    return powered ? "On" : "Off";
}

} // namespace KiddosServices
