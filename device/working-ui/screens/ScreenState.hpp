// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"
#include "../services/WifiOnDemandFlow.hpp"
#include "../services/WifiService.hpp"
#include "../services/WifiSessionModel.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace KiddosScreens {

// Wi-Fi screen interaction state. Device operations remain in WifiService.
struct WifiState {
    std::vector<WifiNetwork> networks;
    int selectedRow = 0;
    int scrollOffset = 0;
    std::string listMessage = "SCAN FOR NETWORKS";
    bool scanAttempted = false;
    bool networkScanRetryAvailable = false;

    std::string password;
    int passwordCursor = 0;
    int passwordChar = 0;
    int keyboardRow = 0;
    int keyboardCol = 0;
    bool keyboardShift = false;
    bool keyboardSymbols = false;
    bool needsPassword = false;

    WifiStatus status = WifiStatus::Unknown;
    std::string ipAddress;
    std::string macAddress;
    bool powered = false;
    bool powerKnown = false;
    bool statusProbeLogged = false;
    KiddosServices::WifiReading lastReading;
    bool commandError = false;
    KiddosServices::WifiPagePhase pagePhase =
        KiddosServices::WifiPagePhase::Uninitialized;
    KiddosServices::WifiOperation serviceStartup;
    KiddosServices::WifiOperation powerChange;
    bool pendingPowerRequest = false;
    bool pendingPowerEnabled = false;
    bool powerCommandIssued = false;
    bool powerVerificationPending = false;
    std::uint32_t serviceStatusDeadline = 0;
    std::uint32_t nextServiceStatusPoll = 0;
    std::uint32_t powerVerificationDeadline = 0;
    std::uint32_t nextPowerStatusPoll = 0;
    KiddosServices::WifiConnection connection;
    KiddosServices::WifiSessionModel session;
    KiddosServices::WifiTask networkTask;
    KiddosServices::WifiTaskKind networkTaskKind =
        KiddosServices::WifiTaskKind::None;
    KiddosServices::WifiMonitor monitor;
    bool monitorStarted = false;
    bool mediaReturnObserveOnly = false;
    bool mediaReturnTargetEnabled = false;
    bool deferNetworkDiscoveryUntilSettings = false;
    bool pendingManualConnect = false;
    WifiNetwork pendingManualNetwork;
    std::string pendingManualPassword;
};

// Shared selection state; each media workflow keeps an independent instance.
struct BrowserSelectionState {
    int selectedRow = 0;
    int scrollOffset = 0;
};

// Persistent browsing state survives SDL UI teardown during external playback.
struct MediaBrowserState {
    BrowserSelectionState games;
    BrowserSelectionState movies;
    BrowserSelectionState tvShows;
    BrowserSelectionState music;       // Four playlist slots.
    BrowserSelectionState musicTracks;  // Tracks in the open playlist.
    int musicPlaylistIndex = -1;
    bool musicTrackListFromNowPlaying = false;
};

// Battery and connection indicators are shared chrome, not screen workflow state.
struct StatusBarState {
    int batteryPercent = -1;
    bool externalPower = false;
    std::uint32_t lastPoll = 0;
};

} // namespace KiddosScreens
