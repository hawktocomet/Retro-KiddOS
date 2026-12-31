// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "WifiSessionModel.hpp"

namespace KiddosServices {

// Wi-Fi UI workers are owned by the SDL UI instance and must be cancelled
// before that instance is destroyed for full-screen playback. Keep the
// parent's radio intent separately so the new Home UI can re-observe ConnMan
// and finish a toggle that was in flight at the handoff.
struct WifiMediaLaunchHandoff {
    bool radioWasManaged = false;
    bool requestedEnabled = false;
    bool pendingPowerRequest = false;
    bool actualPowerKnown = false;
    bool actualEnabled = false;
    bool servicesWereReady = false;
    bool serviceStartupWasInFlight = false;
};

enum class WifiMediaResumeAction {
    LeaveUninitialized,
    ObserveExisting
};

inline WifiMediaLaunchHandoff captureWifiMediaLaunchHandoff(
        const WifiSessionModel& session,
        bool pendingPowerRequest,
        bool pendingPowerEnabled,
        bool serviceStartupInFlight) {
    WifiMediaLaunchHandoff handoff;
    handoff.radioWasManaged =
        session.services != WifiPagePhase::Uninitialized ||
        session.actualPowerKnown || pendingPowerRequest ||
        serviceStartupInFlight;
    handoff.requestedEnabled = pendingPowerRequest
        ? pendingPowerEnabled : session.requestedEnabled;
    handoff.pendingPowerRequest = pendingPowerRequest;
    handoff.actualPowerKnown = session.actualPowerKnown;
    handoff.actualEnabled = session.actualEnabled;
    handoff.servicesWereReady = session.services == WifiPagePhase::Ready;
    handoff.serviceStartupWasInFlight = serviceStartupInFlight ||
        session.services == WifiPagePhase::Initializing;
    return handoff;
}

inline WifiMediaResumeAction wifiMediaResumeAction(
        const WifiMediaLaunchHandoff& handoff) {
    // Media playback never owns the system radio. If ConnMan had been touched
    // before handoff, attach a read-only observer; never replay an old toggle
    // or start networking as a side effect of returning to Home.
    return handoff.radioWasManaged
        ? WifiMediaResumeAction::ObserveExisting
        : WifiMediaResumeAction::LeaveUninitialized;
}

inline bool wifiObservationHasActiveConnection(
        const char* connmanState, const char* supplicantState) {
    const auto is = [](const char* left, const char* right) {
        return left && right && std::string(left) == right;
    };
    return is(connmanState, "online") || is(connmanState, "ready") ||
        is(connmanState, "configuration") ||
        is(connmanState, "association") ||
        is(supplicantState, "authenticating") ||
        is(supplicantState, "4way_handshake") ||
        is(supplicantState, "group_handshake") ||
        is(supplicantState, "associating") ||
        is(supplicantState, "associated");
}

} // namespace KiddosServices
