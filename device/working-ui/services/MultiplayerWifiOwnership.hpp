// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>
#include <vector>

namespace KiddosMultiplayer {

struct WifiProfileState {
    std::string serviceId;
    bool autoConnect = false;
    bool connected = false;
};

struct WifiState {
    bool powered = false;
    bool connected = false;
    std::string connectedServiceId;
    bool powerSaveOn = false;
    bool powerSaveKnown = false;
    std::vector<WifiProfileState> profiles;
};

class WifiOwnershipBackend {
public:
    virtual ~WifiOwnershipBackend() = default;
    virtual bool inspect(WifiState& state) = 0;
    virtual bool setPowered(bool powered) = 0;
    virtual bool setPowerSave(bool enabled) = 0;
    virtual bool setAutoConnect(const std::string& serviceId,
                                bool enabled) = 0;
    virtual bool disconnect(const std::string& serviceId) = 0;
    virtual bool restoreSavedProfile(const std::string& serviceId,
                                     int timeoutSeconds) = 0;
};

// Claims ConnMan-managed wlan0 for the duration of a direct-link session.
// ConnMan remains the sole owner of wlan0; KiddOS manages p2p0 separately.
class MultiplayerWifiOwnership {
public:
    explicit MultiplayerWifiOwnership(WifiOwnershipBackend& backend);
    ~MultiplayerWifiOwnership();

    MultiplayerWifiOwnership(const MultiplayerWifiOwnership&) = delete;
    MultiplayerWifiOwnership& operator=(const MultiplayerWifiOwnership&) =
        delete;

    bool acquire();
    bool release();

private:
    bool rollback();

    WifiOwnershipBackend& backend_;
    std::vector<WifiProfileState> originalProfiles_;
    std::string originalConnectedServiceId_;
    bool originalPower_ = true;
    bool originalPowerSaveOn_ = false;
    bool snapshotReady_ = false;
    bool acquired_ = false;
};

WifiOwnershipBackend& systemWifiOwnershipBackend();

} // namespace KiddosMultiplayer
