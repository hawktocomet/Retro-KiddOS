// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerWifiOwnership.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

class FakeBackend final : public WifiOwnershipBackend {
public:
    WifiState state;
    std::vector<std::string> calls;
    bool failNextAutoConnect = false;
    bool failRestore = false;

    bool inspect(WifiState& result) override {
        calls.emplace_back("inspect");
        result = state;
        return true;
    }

    bool setPowered(bool powered) override {
        calls.emplace_back(powered ? "power:on" : "power:off");
        state.powered = powered;
        return true;
    }

    bool setPowerSave(bool enabled) override {
        calls.emplace_back(enabled ? "power-save:on" : "power-save:off");
        state.powerSaveOn = enabled;
        state.powerSaveKnown = true;
        return true;
    }

    bool setAutoConnect(const std::string& id, bool enabled) override {
        calls.emplace_back(std::string("autoconnect:") + id +
                           (enabled ? ":on" : ":off"));
        if (failNextAutoConnect) {
            failNextAutoConnect = false;
            return false;
        }
        for (auto& profile : state.profiles)
            if (profile.serviceId == id) profile.autoConnect = enabled;
        return true;
    }

    bool disconnect(const std::string& id) override {
        calls.emplace_back("disconnect:" + id);
        state.connected = false;
        state.connectedServiceId.clear();
        for (auto& profile : state.profiles) profile.connected = false;
        return true;
    }

    bool restoreSavedProfile(const std::string& id,
                             int timeoutSeconds) override {
        calls.emplace_back("restore:" + id + ":" +
                           std::to_string(timeoutSeconds));
        if (failRestore) return false;
        state.connected = true;
        state.connectedServiceId = id;
        return true;
    }
};

FakeBackend connectedBackend() {
    FakeBackend backend;
    backend.state.powered = true;
    backend.state.powerSaveKnown = true;
    backend.state.connected = true;
    backend.state.connectedServiceId = "wifi_home";
    backend.state.profiles = {
        {"wifi_home", true, true},
        {"wifi_guest", false, false}
    };
    return backend;
}

void testClaimsAndRestoresConnectedHome() {
    FakeBackend backend = connectedBackend();
    {
        MultiplayerWifiOwnership ownership(backend);
        check(ownership.acquire(),
              "claims wlan0 after disabling saved auto-connect profiles");
        check(!backend.state.connected && backend.state.powered,
              "keeps wlan0 powered and disconnected for portable multiplayer");
        check(!backend.state.profiles[0].autoConnect &&
                  !backend.state.profiles[1].autoConnect,
              "prevents ConnMan from reconnecting during the direct session");
        check(ownership.release(),
              "restores normal Wi-Fi state after multiplayer stops");
    }

    const auto restored = std::find(backend.calls.begin(), backend.calls.end(),
                                    "restore:wifi_home:120");
    const auto autoconnect = std::find(backend.calls.begin(), backend.calls.end(),
                                      "autoconnect:wifi_home:on");
    check(restored != backend.calls.end() &&
              autoconnect != backend.calls.end() && restored < autoconnect,
          "connects the saved service before restoring its auto-connect flag");
    check(backend.state.connected && backend.state.profiles[0].autoConnect,
          "returns the previously connected profile to its original state");
}

void testOfflineSessionDoesNotRequireHomeWifi() {
    FakeBackend backend;
    backend.state.powered = true;
    backend.state.powerSaveKnown = true;
    backend.state.profiles = {{"wifi_home", true, false}};
    MultiplayerWifiOwnership ownership(backend);

    check(ownership.acquire(),
          "starts portable multiplayer when no home profile is connected");
    check(!backend.state.connected && backend.state.powered,
          "leaves wlan0 ready without depending on an external access point");
    check(ownership.release(), "restores the offline Wi-Fi profile policy");
    check(backend.state.profiles[0].autoConnect,
          "restores the saved auto-connect setting after an offline session");
}

void testFailureRollsBackOwnership() {
    FakeBackend backend = connectedBackend();
    backend.failNextAutoConnect = true;
    MultiplayerWifiOwnership ownership(backend);

    check(!ownership.acquire(),
          "refuses to start when ConnMan ownership cannot be made explicit");
    check(backend.state.profiles[0].autoConnect && backend.state.connected,
          "rolls back profile state when ownership setup fails");
}

void testWifiPowerIsRestored() {
    FakeBackend backend;
    backend.state.powered = false;
    backend.state.powerSaveKnown = true;
    backend.state.profiles = {{"wifi_home", false, false}};
    MultiplayerWifiOwnership ownership(backend);

    check(ownership.acquire() && backend.state.powered,
          "temporarily enables the radio for a direct session");
    check(ownership.release() && !backend.state.powered,
          "restores the prior Wi-Fi power state after the session");
}

} // namespace

int main() {
    testClaimsAndRestoresConnectedHome();
    testOfflineSessionDoesNotRequireHomeWifi();
    testFailureRollsBackOwnership();
    testWifiPowerIsRestored();
    return failures == 0 ? 0 : 1;
}
