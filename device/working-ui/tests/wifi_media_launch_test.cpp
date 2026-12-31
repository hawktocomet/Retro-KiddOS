// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/WifiMediaLaunchHandoff.hpp"

#include <iostream>

int main() {
    using namespace KiddosServices;

    WifiSessionModel untouched;
    auto handoff = captureWifiMediaLaunchHandoff(untouched, false, false,
                                                   false);
    if (wifiMediaResumeAction(handoff) !=
            WifiMediaResumeAction::LeaveUninitialized ||
        handoff.requestedEnabled || untouched.detail(WifiSessionModel::Clock::now()) !=
            "Wi-Fi is off" || untouched.compact(WifiSessionModel::Clock::now()) !=
            "Off") {
        std::cerr << "default-off media launch must not start networking\n";
        return 1;
    }

    WifiSessionModel enabled;
    enabled.servicesReady();
    enabled.observeRadio(true, true);
    enabled.requestPower(true);
    handoff = captureWifiMediaLaunchHandoff(enabled, false, false, false);
    if (!handoff.radioWasManaged || !handoff.requestedEnabled ||
        wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "enabled radio intent must be re-observed after media\n";
        return 2;
    }

    WifiSessionModel disabled;
    disabled.servicesReady();
    disabled.observeRadio(true, false);
    handoff = captureWifiMediaLaunchHandoff(disabled, false, false, false);
    if (!handoff.radioWasManaged || handoff.requestedEnabled ||
        wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "managed disabled radio must stay disabled after media\n";
        return 3;
    }

    // A pending UI command is never replayed after media. The live ConnMan
    // observation is authoritative once its monitor is attached.
    WifiSessionModel readyOff;
    readyOff.servicesReady();
    readyOff.observeRadio(true, false);
    handoff = captureWifiMediaLaunchHandoff(readyOff, true, true, false);
    if (!handoff.requestedEnabled ||
        wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "pending enable must be observed, not replayed\n";
        return 4;
    }

    WifiSessionModel starting;
    starting.beginServices(true);
    handoff = captureWifiMediaLaunchHandoff(starting, true, true, true);
    if (!handoff.serviceStartupWasInFlight ||
        wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "media return must not restart network services\n";
        return 5;
    }

    WifiSessionModel readyOn;
    readyOn.servicesReady();
    readyOn.observeRadio(true, true);
    readyOn.requestPower(true);
    handoff = captureWifiMediaLaunchHandoff(readyOn, true, false, false);
    if (handoff.requestedEnabled ||
        wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "pending disable must not be replayed at media return\n";
        return 6;
    }

    if (!wifiObservationHasActiveConnection("online", "completed") ||
        !wifiObservationHasActiveConnection("ready", "completed") ||
        !wifiObservationHasActiveConnection("association", "associating") ||
        wifiObservationHasActiveConnection("idle", "inactive")) {
        std::cerr << "media return must classify live backend connection states\n";
        return 7;
    }

    WifiSessionModel readyConnected;
    readyConnected.servicesReady();
    readyConnected.observeRadio(true, true);
    readyConnected.requestPower(true);
    handoff = captureWifiMediaLaunchHandoff(readyConnected, false, false, false);
    if (wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "connected service must be observed without radio changes\n";
        return 8;
    }

    WifiSessionModel knownOnButNotReady;
    knownOnButNotReady.observeRadio(true, true);
    knownOnButNotReady.requestPower(false);
    handoff = captureWifiMediaLaunchHandoff(
        knownOnButNotReady, false, false, false);
    if (wifiMediaResumeAction(handoff) != WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "known radio mismatch must be observed without a command\n";
        return 10;
    }

    WifiSessionModel readyOffStartup;
    readyOffStartup.beginServices(false);
    handoff = captureWifiMediaLaunchHandoff(readyOffStartup, false, false, true);
    if (wifiMediaResumeAction(handoff) !=
            WifiMediaResumeAction::ObserveExisting) {
        std::cerr << "disabled Wi-Fi must only observe interrupted initialization\n";
        return 9;
    }

    std::cout << "PASS: media handoff observes live radio state without replaying power commands\n";
    return 0;
}
