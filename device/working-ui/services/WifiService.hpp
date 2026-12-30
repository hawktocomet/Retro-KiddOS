// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"

#include <chrono>
#include <sys/types.h>
#include <string>
#include <vector>

namespace KiddosServices {

struct WifiReading {
    WifiStatus status = WifiStatus::Unknown;
    bool powerKnown = false;
    bool powered = false;
    bool commandSucceeded = false;
    bool commandTimedOut = false;
    bool technologyFound = false;
    int commandExitCode = -1;
};

struct WifiInterfaceInfo {
    std::string ipAddress;
    std::string macAddress;
};

enum class WifiScanError {
    None,
    StartFailed,
    HelperFailed,
    ScanFailed
};

struct WifiScanResult {
    WifiScanError error = WifiScanError::None;
    std::vector<WifiNetwork> networks;

    bool success() const {
        return error == WifiScanError::None;
    }
};

struct WifiConnection {
    pid_t pid = -1;
    int outputFd = -1;
    std::string outputText;
};

// Long-running service and radio operations are polled from the SDL loop so
// systemd or ConnMan readiness cannot block controller input.
struct WifiOperation {
    pid_t pid = -1;
    std::chrono::steady_clock::time_point deadline{};
    bool startsNetworkServices = false;
    int stage = 0;
    std::string executable;
};

enum class WifiOperationResult {
    Idle,
    Running,
    Succeeded,
    Failed,
    TimedOut
};

enum class WifiConnectionResult {
    Idle,
    Running,
    Connected,
    NeedsPassword,
    Failed
};

WifiReading readWifiStatus();
// Writes a bounded, credential-free event to the persistent diagnostics area
// and the system journal. Messages must not contain SSIDs or passwords.
void recordWifiDiagnostic(const std::string& message);
// Start network access only after a parent opens Wi-Fi management.
bool startWifiServicesAsync(
    WifiOperation& operation,
    std::chrono::seconds timeout = std::chrono::seconds(30));
bool setWifiPowerAsync(
    bool enabled,
    WifiOperation& operation,
    std::chrono::seconds timeout = std::chrono::seconds(10));
WifiOperationResult pollWifiOperation(WifiOperation& operation);
void cancelWifiOperation(WifiOperation& operation);
WifiInterfaceInfo readWifiInterfaceInfo();
bool forgetWifiNetwork(const std::string& helperPath,
                       const std::string& servicePath);

WifiScanResult loadWifiNetworks(const std::string& helperPath, bool scan);

bool startWifiConnection(WifiConnection& connection,
                         const std::string& helperPath,
                         const WifiNetwork& network,
                         const std::string& password);
WifiConnectionResult pollWifiConnection(WifiConnection& connection);
void cancelWifiConnection(WifiConnection& connection);

} // namespace KiddosServices
