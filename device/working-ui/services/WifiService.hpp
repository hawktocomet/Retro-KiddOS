// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"

#include <chrono>
#include <cstdint>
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
    std::string progress;
    std::chrono::steady_clock::time_point deadline{};
    std::chrono::steady_clock::time_point cancelDeadline{};
    bool cancelRequested = false;
    bool killSent = false;
    bool timedOut = false;
};

enum class WifiTaskKind { None, List, Scan, Forget, Disconnect };
enum class WifiTaskResult { Idle, Running, Succeeded, Failed, TimedOut, Cancelled };

struct WifiTask {
    pid_t pid = -1;
    int outputFd = -1;
    std::string outputText;
    std::chrono::steady_clock::time_point deadline{};
    WifiTaskKind kind = WifiTaskKind::None;
    bool cancelRequested = false;
    bool killSent = false;
    bool timedOut = false;
};

struct WifiObservation {
    bool technologyFound = false;
    bool powerKnown = false;
    bool powered = false;
    bool scanning = false;
    std::string connectionState;
    std::string networkName;
    std::string servicePath;
    std::string ipv4;
    std::string supplicantState;
    int strength = -1;
    bool saved = false;
    bool autoConnect = false;
};

enum class WifiMonitorResult { Idle, Running, Ready, Updated, Failed, Exited };

struct WifiMonitor {
    pid_t pid = -1;
    int outputFd = -1;
    std::string pendingText;
    std::chrono::steady_clock::time_point deadline{};
    bool ready = false;
    bool failed = false;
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
    IncorrectPassword,
    TimedOut,
    Cancelled,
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
bool startWifiNetworkTask(WifiTask& task, const std::string& helperPath,
                          WifiTaskKind kind, const std::string& servicePath = {},
                          std::chrono::milliseconds timeout =
                              std::chrono::seconds(45));
WifiTaskResult pollWifiNetworkTask(WifiTask& task,
                                   std::vector<WifiNetwork>& networks);
void cancelWifiNetworkTask(WifiTask& task);

bool startWifiMonitor(WifiMonitor& monitor, const std::string& helperPath);
WifiMonitorResult pollWifiMonitor(WifiMonitor& monitor,
                                  WifiObservation& observation);
void cancelWifiMonitor(WifiMonitor& monitor);

bool startWifiConnection(WifiConnection& connection,
                         const std::string& helperPath,
                         const WifiNetwork& network,
                         const std::string& password);
WifiConnectionResult pollWifiConnection(WifiConnection& connection);
void cancelWifiConnection(WifiConnection& connection);

} // namespace KiddosServices
