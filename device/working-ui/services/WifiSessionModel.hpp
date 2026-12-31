// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "WifiOnDemandFlow.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>

namespace KiddosServices {

enum class WifiDiscoveryPhase { Idle, Scanning, Available, Empty, Failed };
enum class WifiConnectionPhase {
    Idle,
    Connecting,
    Authenticating,
    ObtainingAddress,
    Connected,
    Lost,
    RetryWaiting,
    Failed,
    Cancelled
};
enum class WifiConnectionSource {
    None,
    Manual,
    SavedAutomatic,
    AutoReconnect,
    ManualRetry
};
enum class WifiFailureReason {
    None,
    IncorrectPassword,
    PasswordRequired,
    NetworkUnavailable,
    TimedOut,
    Cancelled,
    Generic
};

// One authoritative in-process view of requested radio state, observed radio
// state, discovery, connection progress, and retry intent. Parent Center and
// the Home header render labels from this object instead of keeping separate
// interpretations of ConnMan.
class WifiSessionModel {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    WifiPagePhase services = WifiPagePhase::Uninitialized;
    bool requestedEnabled = false;
    bool actualPowerKnown = false;
    bool actualEnabled = false;
    bool radioRequestFailed = false;
    WifiDiscoveryPhase discovery = WifiDiscoveryPhase::Idle;
    WifiConnectionPhase connection = WifiConnectionPhase::Idle;
    WifiConnectionSource source = WifiConnectionSource::None;
    WifiFailureReason failure = WifiFailureReason::None;
    std::string servicePath;
    std::string networkName;
    std::string ipv4;
    bool savedNetwork = false;
    bool autoConnect = false;
    unsigned retryCount = 0;
    bool retryArmed = false;
    bool reconnectSuppressed = false;
    TimePoint retryAt{};

    void beginServices(bool requestedPower) {
        services = WifiPagePhase::Initializing;
        requestedEnabled = requestedPower;
        actualPowerKnown = false;
        radioRequestFailed = false;
        failure = WifiFailureReason::None;
    }

    void servicesReady() {
        services = WifiPagePhase::Ready;
        failure = WifiFailureReason::None;
    }

    void servicesFailed() {
        services = WifiPagePhase::Failed;
        failure = WifiFailureReason::Generic;
        retryArmed = false;
    }

    void requestPower(bool enabled) {
        requestedEnabled = enabled;
        radioRequestFailed = false;
        if (enabled) reconnectSuppressed = false;
        if (!enabled) {
            reconnectSuppressed = true;
            retryArmed = false;
            discovery = WifiDiscoveryPhase::Idle;
            connection = WifiConnectionPhase::Idle;
            source = WifiConnectionSource::None;
            servicePath.clear();
            networkName.clear();
            ipv4.clear();
            failure = WifiFailureReason::None;
            retryCount = 0;
        }
    }

    void observeRadio(bool known, bool enabled) {
        const bool changed = known &&
            (!actualPowerKnown || actualEnabled != enabled);
        actualPowerKnown = known;
        if (!known) return;
        actualEnabled = enabled;
        if (radioRequestFailed && changed) radioRequestFailed = false;
        if (radioRequestFailed) requestedEnabled = enabled;
        if (!enabled) {
            reconnectSuppressed = true;
            discovery = WifiDiscoveryPhase::Idle;
            connection = WifiConnectionPhase::Idle;
            source = WifiConnectionSource::None;
            retryArmed = false;
            ipv4.clear();
            failure = WifiFailureReason::None;
            retryCount = 0;
        }
    }

    bool radioRequestSatisfied() const noexcept {
        return actualPowerKnown && requestedEnabled == actualEnabled;
    }

    void radioRequestFailedNow() noexcept {
        radioRequestFailed = true;
        if (actualPowerKnown) requestedEnabled = actualEnabled;
    }

    void scanStarted() {
        if (actualPowerKnown && actualEnabled)
            discovery = WifiDiscoveryPhase::Scanning;
    }

    void scanFinished(bool succeeded, bool hasNetworks) {
        if (!succeeded) discovery = WifiDiscoveryPhase::Failed;
        else discovery = hasNetworks ? WifiDiscoveryPhase::Available
                                     : WifiDiscoveryPhase::Empty;
    }

    bool beginConnection(const std::string& name,
                         const std::string& path,
                         WifiConnectionSource requestedSource,
                         bool saved,
                         bool mayAutoConnect) {
        if (!actualPowerKnown || !actualEnabled ||
            requestedSource == WifiConnectionSource::None)
            return false;
        const bool active = connection == WifiConnectionPhase::Connecting ||
            connection == WifiConnectionPhase::Authenticating ||
            connection == WifiConnectionPhase::ObtainingAddress;
        const bool incomingAutomatic =
            requestedSource == WifiConnectionSource::SavedAutomatic ||
            requestedSource == WifiConnectionSource::AutoReconnect;
        if (active && incomingAutomatic) return false;
        if (active && source == WifiConnectionSource::Manual &&
            requestedSource != WifiConnectionSource::Manual &&
            requestedSource != WifiConnectionSource::ManualRetry)
            return false;
        retryArmed = false;
        retryCount = 0;
        reconnectSuppressed = false;
        source = requestedSource;
        servicePath = path;
        networkName = name;
        savedNetwork = saved;
        autoConnect = mayAutoConnect;
        ipv4.clear();
        failure = WifiFailureReason::None;
        connection = WifiConnectionPhase::Connecting;
        return true;
    }

    void connectionProgress(WifiConnectionPhase phase) {
        if (phase == WifiConnectionPhase::Idle ||
            phase == WifiConnectionPhase::Connected ||
            phase == WifiConnectionPhase::Lost ||
            phase == WifiConnectionPhase::RetryWaiting ||
            phase == WifiConnectionPhase::Failed ||
            phase == WifiConnectionPhase::Cancelled)
            return;
        connection = phase;
    }

    void connectionSucceeded(std::string address) {
        connection = address.empty() ? WifiConnectionPhase::ObtainingAddress
                                     : WifiConnectionPhase::Connected;
        ipv4 = std::move(address);
        retryArmed = false;
        retryCount = 0;
        failure = WifiFailureReason::None;
    }

    void connectionFailed(WifiFailureReason reason, TimePoint now) {
        connection = WifiConnectionPhase::Failed;
        failure = reason == WifiFailureReason::None
            ? WifiFailureReason::Generic : reason;
        ipv4.clear();
        if (automaticAttempt() && reason != WifiFailureReason::IncorrectPassword)
            armRetry(now);
    }

    void connectionCancelled() {
        connection = WifiConnectionPhase::Cancelled;
        failure = WifiFailureReason::Cancelled;
        retryArmed = false;
        source = WifiConnectionSource::None;
        ipv4.clear();
    }

    void connectionDisconnected() {
        reconnectSuppressed = true;
        connection = WifiConnectionPhase::Idle;
        source = WifiConnectionSource::None;
        failure = WifiFailureReason::None;
        retryArmed = false;
        retryCount = 0;
        servicePath.clear();
        networkName.clear();
        ipv4.clear();
    }

    void connectionNeedsPassword() {
        connection = WifiConnectionPhase::Failed;
        failure = WifiFailureReason::PasswordRequired;
        retryArmed = false;
        ipv4.clear();
    }

    void observeConnection(const std::string& connmanState,
                           const std::string& supplicantState,
                           const std::string& address,
                           TimePoint now) {
        const bool connected = connmanState == "ready" ||
                               connmanState == "online";
        if (connected) {
            connectionSucceeded(address);
            return;
        }
        if ((connection == WifiConnectionPhase::RetryWaiting && retryArmed) ||
            connection == WifiConnectionPhase::Failed ||
            connection == WifiConnectionPhase::Cancelled)
            return;
        if (connmanState == "configuration") {
            connection = WifiConnectionPhase::ObtainingAddress;
            ipv4.clear();
            return;
        }
        if (supplicantState == "authenticating" ||
            supplicantState == "4way_handshake" ||
            supplicantState == "group_handshake") {
            connection = WifiConnectionPhase::Authenticating;
            return;
        }
        if (connmanState == "association" ||
            supplicantState == "associating" ||
            supplicantState == "associated") {
            connection = WifiConnectionPhase::Connecting;
            return;
        }
        if (connection == WifiConnectionPhase::Connected && actualEnabled) {
            connection = WifiConnectionPhase::Lost;
            ipv4.clear();
            if (savedNetwork && autoConnect && requestedEnabled &&
                !reconnectSuppressed) {
                source = WifiConnectionSource::AutoReconnect;
                retryCount = 0;
                armRetry(now);
            }
            return;
        }
        if (source == WifiConnectionSource::None)
            connection = WifiConnectionPhase::Idle;
    }

    bool retryDue(TimePoint now) {
        if (!retryArmed || now < retryAt || !requestedEnabled ||
            !actualPowerKnown || !actualEnabled)
            return false;
        retryArmed = false;
        source = WifiConnectionSource::AutoReconnect;
        ++retryCount;
        connection = WifiConnectionPhase::Connecting;
        failure = WifiFailureReason::None;
        return true;
    }

    void cancelRetry() {
        retryArmed = false;
        if (connection == WifiConnectionPhase::RetryWaiting ||
            connection == WifiConnectionPhase::Lost) {
            connection = WifiConnectionPhase::Idle;
            source = WifiConnectionSource::None;
        }
    }

    std::string detail(TimePoint now) const {
        if (services == WifiPagePhase::Initializing) return "Initializing Wi-Fi...";
        if (services == WifiPagePhase::Failed) return "Wi-Fi could not start. Retry.";
        if (radioRequestFailed) {
            if (!actualPowerKnown) return "Wi-Fi radio state unavailable. Retry.";
            return actualEnabled
                ? "Wi-Fi is on. Radio change failed. Retry."
                : "Wi-Fi is off. Radio change failed. Retry.";
        }
        if (actualPowerKnown && requestedEnabled != actualEnabled)
            return requestedEnabled ? "Enabling Wi-Fi..." : "Disabling Wi-Fi...";
        if (actualPowerKnown && !actualEnabled) return "Wi-Fi is off";
        if (!actualPowerKnown && !requestedEnabled) return "Wi-Fi is off";
        if (connection == WifiConnectionPhase::RetryWaiting && retryArmed) {
            const auto remaining = std::chrono::duration_cast<std::chrono::seconds>(
                retryAt - now + std::chrono::seconds(1)).count();
            return "Connection lost. Retrying in " +
                std::to_string(std::max<std::int64_t>(1, remaining)) + " s";
        }
        if (connection == WifiConnectionPhase::Lost) return "Connection lost";
        if (connection == WifiConnectionPhase::Authenticating)
            return "Authenticating" + toNetworkSuffix();
        if (connection == WifiConnectionPhase::ObtainingAddress)
            return "Obtaining IP address" + toNetworkSuffix();
        if (connection == WifiConnectionPhase::Connecting)
            return attemptPrefix() + toNetworkSuffix("...");
        if (connection == WifiConnectionPhase::Connected) {
            if (networkName.empty()) return "Connected";
            return "Connected to " + networkName;
        }
        if (connection == WifiConnectionPhase::Failed) {
            if (failure == WifiFailureReason::IncorrectPassword)
                return "Incorrect password. Retry.";
            if (failure == WifiFailureReason::PasswordRequired)
                return "Password required. Select network.";
            if (failure == WifiFailureReason::TimedOut)
                return "Connection timed out. Retry.";
            if (failure == WifiFailureReason::NetworkUnavailable)
                return "Network unavailable. Retry.";
            return "Connection failed. Retry.";
        }
        if (discovery == WifiDiscoveryPhase::Scanning)
            return "Scanning for networks...";
        if (discovery == WifiDiscoveryPhase::Empty)
            return "No networks found. Scan again.";
        if (discovery == WifiDiscoveryPhase::Failed)
            return "Network scan failed. Retry.";
        if (actualPowerKnown && actualEnabled) return "Wi-Fi is on";
        return requestedEnabled ? "Initializing Wi-Fi..." : "Wi-Fi is off";
    }

    std::string compact(TimePoint now) const {
        if (services == WifiPagePhase::Initializing) return "Starting";
        if (services == WifiPagePhase::Failed) return "Error";
        if (radioRequestFailed)
            return actualPowerKnown ? (actualEnabled ? "On" : "Off") : "Error";
        if (actualPowerKnown && requestedEnabled != actualEnabled)
            return requestedEnabled ? "Starting" : "Stopping";
        if (actualPowerKnown && !actualEnabled) return "Off";
        if (!actualPowerKnown && !requestedEnabled) return "Off";
        if (connection == WifiConnectionPhase::RetryWaiting ||
            connection == WifiConnectionPhase::Lost) return "Retrying";
        if (connection == WifiConnectionPhase::Authenticating)
            return "Connecting";
        if (connection == WifiConnectionPhase::ObtainingAddress)
            return "Getting IP";
        if (connection == WifiConnectionPhase::Connecting) return "Connecting";
        if (connection == WifiConnectionPhase::Connected) return "Connected";
        if (connection == WifiConnectionPhase::Failed) return "Error";
        if (discovery == WifiDiscoveryPhase::Scanning) return "Scanning";
        (void)now;
        return actualPowerKnown && actualEnabled ? "On" : "Starting";
    }

private:
    bool automaticAttempt() const {
        return source == WifiConnectionSource::SavedAutomatic ||
               source == WifiConnectionSource::AutoReconnect;
    }

    void armRetry(TimePoint now) {
        if (retryCount >= retryDelays.size()) {
            retryArmed = false;
            connection = WifiConnectionPhase::Failed;
            if (failure == WifiFailureReason::None)
                failure = WifiFailureReason::Generic;
            return;
        }
        retryAt = now + retryDelays[retryCount];
        retryArmed = true;
        connection = WifiConnectionPhase::RetryWaiting;
    }

    std::string toNetworkSuffix(const std::string& ending = "") const {
        return networkName.empty() ? ending : " to " + networkName + ending;
    }

    std::string attemptPrefix() const {
        if (source == WifiConnectionSource::SavedAutomatic)
            return "Automatically connecting";
        if (source == WifiConnectionSource::AutoReconnect)
            return "Reconnecting";
        if (source == WifiConnectionSource::ManualRetry)
            return "Retrying connection";
        return "Connecting";
    }

    inline static constexpr std::array<std::chrono::seconds, 3> retryDelays{
        std::chrono::seconds(2), std::chrono::seconds(5),
        std::chrono::seconds(10)
    };
};

} // namespace KiddosServices
