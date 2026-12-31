// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/WifiService.hpp"
#include "../services/WifiOnDemandFlow.hpp"
#include "../services/WifiSessionModel.hpp"

#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <chrono>
#include <thread>
#include <unistd.h>

int main() {
    char temporary[] = "/tmp/kiddos-wifi-service-XXXXXX";
    char* directory = mkdtemp(temporary);
    if (!directory) return 1;
    const std::filesystem::path root(directory);
    const auto helper = root / "wifi_helper.py";
    const auto systemctl = root / "systemctl";
    const auto calls = root / "systemctl-calls.log";
    const auto connmanState = root / "connman-state";
    const auto marker = root / "RESTORE-NETWORK";
    const auto diagnosticDir = root / "diagnostics";
    {
        std::ofstream script(helper);
        script << "#!/usr/bin/python3\n"
               << "import sys,time\n"
               << "if len(sys.argv)>1 and sys.argv[1]=='watch':\n"
               << " print('READY\\t1',flush=True)\n"
               << " print('STATE\\t1\\t1\\t1\\tonline\\tFamily Network\\t"
                  "/net/connman/service/wifi_family\\t74\\t1\\t1\\t"
                  "192.168.1.8\\tcompleted\\t0',flush=True)\n"
               << " time.sleep(1)\n"
               << "elif len(sys.argv)>1 and sys.argv[1] in ('forget','disconnect'):\n"
               << " pass\n"
               << "else:\n"
               << " print('/net/connman/service/wifi_family\\tFamily Network\\t"
                  "74\\tsecured\\tonline\\t1\\t1')\n";
    }
    {
        std::ofstream script(systemctl);
        script << "#!/bin/sh\n"
               << "printf '%s\\n' \"$*\" >> \"$KIDDOS_WIFI_TEST_CALLS\"\n"
               << "case \"$*\" in *connman.service*) "
                  "if [ \"$(cat \"$KIDDOS_WIFI_TEST_CONNMAN_STATE\")\" != stopped ]; "
                  "then exit 31; fi; printf active > \"$KIDDOS_WIFI_TEST_CONNMAN_STATE\";; esac\n"
               << "if [ \"${KIDDOS_WIFI_TEST_FAIL:-0}\" = 1 ]; then exit 42; fi\n"
               << "sleep 0.15\n";
    }
    {
        std::ofstream script(root / "connmanctl");
        script << "#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$KIDDOS_WIFI_TEST_CALLS\"\n"
               << "sleep 0.15\nexit \"${KIDDOS_WIFI_TEST_CONNMAN_EXIT:-0}\"\n";
    }
    std::filesystem::permissions(root / "connmanctl",
        std::filesystem::perms::owner_all | std::filesystem::perms::group_read |
        std::filesystem::perms::group_exec | std::filesystem::perms::others_read |
        std::filesystem::perms::others_exec);
    std::filesystem::permissions(systemctl,
        std::filesystem::perms::owner_all | std::filesystem::perms::group_read |
        std::filesystem::perms::group_exec | std::filesystem::perms::others_read |
        std::filesystem::perms::others_exec);
    setenv("KIDDOS_WIFI_SYSTEMCTL", systemctl.c_str(), 1);
    setenv("KIDDOS_WIFI_TEST_CALLS", calls.c_str(), 1);
    setenv("KIDDOS_WIFI_TEST_CONNMAN_STATE", connmanState.c_str(), 1);
    setenv("KIDDOS_WIFI_CONNMANCTL", (root / "connmanctl").c_str(), 1);
    setenv("KIDDOS_WIFI_DIAGNOSTICS_DIR", diagnosticDir.c_str(), 1);
    {
        std::ofstream state(connmanState);
        state << "stopped";
    }
    if (std::filesystem::exists(marker)) return 5;

    using KiddosServices::WifiPagePhase;
    using KiddosServices::WifiToggleAction;
    if (std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Uninitialized, false, false)) != "Off" ||
        std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Initializing, false, false)) != "Starting" ||
        std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Ready, true, true)) != "On" ||
        std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Ready, true, false)) != "Off" ||
        std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Ready, false, false)) != "Error" ||
        std::string(KiddosServices::wifiPowerDisplayLabel(
            WifiPagePhase::Failed, false, false)) != "Error") return 15;

    KiddosServices::WifiSessionModel session;
    using Session = KiddosServices::WifiSessionModel;
    using ConnectionPhase = KiddosServices::WifiConnectionPhase;
    using ConnectionSource = KiddosServices::WifiConnectionSource;
    using Failure = KiddosServices::WifiFailureReason;
    const auto sessionNow = Session::Clock::now();
    if (session.detail(sessionNow) != "Wi-Fi is off") return 25;
    session.beginServices(true);
    if (session.compact(sessionNow) != "Starting") return 26;
    session.servicesReady();
    session.observeRadio(true, true);
    session.scanStarted();
    if (session.detail(sessionNow) != "Scanning for networks...") return 27;
    session.scanFinished(true, true);
    session.scanStarted();
    session.scanFinished(true, false);
    if (session.detail(sessionNow) != "No networks found. Scan again.")
        return 50;
    session.scanFinished(true, true);
    if (!session.beginConnection("Family Network",
            "/net/connman/service/wifi_family",
            ConnectionSource::SavedAutomatic, true, true)) return 28;
    if (session.beginConnection("Other", "/net/connman/service/wifi_other",
            ConnectionSource::AutoReconnect, true, true)) return 29;
    session.connectionProgress(ConnectionPhase::Authenticating);
    if (session.detail(sessionNow).find("Authenticating") != 0 ||
        session.compact(sessionNow) != "Connecting") return 30;
    session.connectionProgress(ConnectionPhase::ObtainingAddress);
    if (session.detail(sessionNow).find("Obtaining IP address") != 0) return 31;
    session.connectionSucceeded("192.168.1.8");
    if (session.compact(sessionNow) != "Connected" ||
        session.detail(sessionNow) != "Connected to Family Network") return 32;
    session.observeConnection("idle", "unknown", "", sessionNow);
    if (session.connection != ConnectionPhase::RetryWaiting ||
        !session.retryArmed) return 33;
    if (session.retryDue(session.retryAt - std::chrono::milliseconds(1))) return 34;
    if (!session.retryDue(session.retryAt)) return 35;
    session.connectionFailed(Failure::TimedOut, sessionNow);
    if (session.detail(sessionNow).find("Retrying in") == std::string::npos)
        return 36;
    session.cancelRetry();
    session.requestPower(false);
    if (session.compact(sessionNow) != "Stopping" || session.retryArmed) return 37;
    // ConnMan can publish Powered before connmanctl exits. The observation
    // alone is authoritative and must satisfy the pending radio request.
    KiddosServices::WifiSessionModel signalBeforeCommandExit;
    signalBeforeCommandExit.servicesReady();
    signalBeforeCommandExit.observeRadio(true, true);
    signalBeforeCommandExit.requestPower(false);
    signalBeforeCommandExit.observeRadio(true, false);
    if (!signalBeforeCommandExit.radioRequestSatisfied() ||
        signalBeforeCommandExit.compact(sessionNow) != "Off") return 70;

    KiddosServices::WifiSessionModel failedRadioRequest;
    failedRadioRequest.servicesReady();
    failedRadioRequest.observeRadio(true, true);
    failedRadioRequest.requestPower(false);
    failedRadioRequest.radioRequestFailedNow();
    if (failedRadioRequest.compact(sessionNow) != "On" ||
        failedRadioRequest.detail(sessionNow).find("Wi-Fi is on") != 0 ||
        failedRadioRequest.requestedEnabled !=
            failedRadioRequest.actualEnabled) return 71;
    KiddosServices::WifiSessionModel invalidCredential;
    invalidCredential.servicesReady();
    invalidCredential.requestPower(true);
    invalidCredential.observeRadio(true, true);
    if (!invalidCredential.beginConnection("Saved",
            "/net/connman/service/wifi_saved",
            ConnectionSource::SavedAutomatic, true, true)) return 44;
    invalidCredential.connectionFailed(Failure::IncorrectPassword, sessionNow);
    if (invalidCredential.retryArmed ||
        invalidCredential.detail(sessionNow) != "Incorrect password. Retry.")
        return 45;
    KiddosServices::WifiSessionModel manualSelection;
    manualSelection.servicesReady();
    manualSelection.observeRadio(true, true);
    if (!manualSelection.beginConnection("Manual",
            "/net/connman/service/wifi_manual",
            ConnectionSource::Manual, false, false)) return 51;
    if (manualSelection.beginConnection("Auto",
            "/net/connman/service/wifi_auto",
            ConnectionSource::SavedAutomatic, true, true)) return 52;
    manualSelection.connectionCancelled();
    if (manualSelection.connection != ConnectionPhase::Cancelled ||
        manualSelection.retryArmed) return 53;
    KiddosServices::WifiSessionModel missingCredential;
    missingCredential.servicesReady();
    missingCredential.requestPower(true);
    missingCredential.observeRadio(true, true);
    if (!missingCredential.beginConnection("New Network",
            "/net/connman/service/wifi_new",
            ConnectionSource::SavedAutomatic, true, true)) return 46;
    missingCredential.connectionNeedsPassword();
    if (missingCredential.retryArmed ||
        missingCredential.detail(sessionNow) !=
            "Password required. Select network.") return 47;

    KiddosServices::WifiSessionModel notReady;
    notReady.beginServices(true);
    notReady.servicesReady();
    if (notReady.beginConnection("Delayed radio",
            "/net/connman/service/wifi_delayed",
            ConnectionSource::Manual, false, false)) return 54;
    notReady.observeRadio(true, true);
    if (!notReady.beginConnection("Delayed radio",
            "/net/connman/service/wifi_delayed",
            ConnectionSource::Manual, false, false)) return 55;
    notReady.connectionProgress(ConnectionPhase::Authenticating);
    notReady.requestPower(false);
    if (notReady.connection != ConnectionPhase::Idle ||
        notReady.retryArmed || notReady.requestedEnabled ||
        !notReady.reconnectSuppressed) return 56;

    KiddosServices::WifiSessionModel retrySequence;
    retrySequence.servicesReady();
    retrySequence.requestPower(true);
    retrySequence.observeRadio(true, true);
    if (!retrySequence.beginConnection("Saved network",
            "/net/connman/service/wifi_retry",
            ConnectionSource::SavedAutomatic, true, true)) return 57;
    retrySequence.connectionFailed(Failure::TimedOut, sessionNow);
    if (!retrySequence.retryArmed || retrySequence.retryAt !=
            sessionNow + std::chrono::seconds(2)) return 58;
    if (!retrySequence.retryDue(retrySequence.retryAt)) return 59;
    retrySequence.connectionFailed(Failure::NetworkUnavailable, sessionNow);
    if (!retrySequence.retryArmed || retrySequence.retryAt !=
            sessionNow + std::chrono::seconds(5)) return 60;
    if (!retrySequence.retryDue(retrySequence.retryAt)) return 61;
    retrySequence.connectionFailed(Failure::TimedOut, sessionNow);
    if (!retrySequence.retryArmed || retrySequence.retryAt !=
            sessionNow + std::chrono::seconds(10)) return 62;
    if (!retrySequence.retryDue(retrySequence.retryAt)) return 63;
    retrySequence.connectionFailed(Failure::TimedOut, sessionNow);
    if (retrySequence.retryArmed ||
        retrySequence.connection != ConnectionPhase::Failed) return 64;

    KiddosServices::WifiSessionModel manualRetry;
    manualRetry.servicesReady();
    manualRetry.requestPower(true);
    manualRetry.observeRadio(true, true);
    if (!manualRetry.beginConnection("Manual retry",
            "/net/connman/service/wifi_manual_retry",
            ConnectionSource::ManualRetry, true, false) ||
        manualRetry.detail(sessionNow).find("Retrying connection") != 0)
        return 65;
    manualRetry.connectionFailed(Failure::TimedOut, sessionNow);
    if (manualRetry.retryArmed) return 66;

    KiddosServices::WifiSessionModel disableDuringRetry;
    disableDuringRetry.servicesReady();
    disableDuringRetry.requestPower(true);
    disableDuringRetry.observeRadio(true, true);
    if (!disableDuringRetry.beginConnection("Saved network",
            "/net/connman/service/wifi_disable",
            ConnectionSource::SavedAutomatic, true, true)) return 67;
    disableDuringRetry.connectionFailed(Failure::TimedOut, sessionNow);
    if (!disableDuringRetry.retryArmed) return 68;
    disableDuringRetry.requestPower(false);
    if (disableDuringRetry.retryArmed ||
        disableDuringRetry.connection != ConnectionPhase::Idle ||
        !disableDuringRetry.reconnectSuppressed) return 69;

    KiddosServices::recordWifiDiagnostic("test persistent diagnostic event");
    const auto diagnosticLog = diagnosticDir / "wifi-control.log";
    if (!std::filesystem::exists(diagnosticLog)) return 16;
    const auto initialAction = KiddosServices::wifiToggleAction(
        WifiPagePhase::Uninitialized, false, false);
    if (initialAction != WifiToggleAction::StartAndEnable) return 7;
    if (KiddosServices::wifiToggleAction(
            WifiPagePhase::Initializing, false, false) !=
        WifiToggleAction::QueueEnable) return 8;

    KiddosServices::WifiOperation startup;
    const auto startAt = std::chrono::steady_clock::now();
    if (!KiddosServices::startWifiServicesAsync(startup)) return 9;
    if (std::chrono::steady_clock::now() - startAt >=
        std::chrono::milliseconds(100)) return 10;
    auto startupResult = KiddosServices::WifiOperationResult::Running;
    const auto startupDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(3);
    while (startupResult == KiddosServices::WifiOperationResult::Running &&
           std::chrono::steady_clock::now() < startupDeadline) {
        startupResult = KiddosServices::pollWifiOperation(startup);
        if (startupResult == KiddosServices::WifiOperationResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    std::ifstream stateFile(connmanState);
    std::string stateText;
    stateFile >> stateText;
    if (startupResult != KiddosServices::WifiOperationResult::Succeeded ||
        stateText != "active" || std::filesystem::exists(marker)) return 11;

    if (KiddosServices::wifiToggleAction(
            WifiPagePhase::Ready, true, false) != WifiToggleAction::Enable)
        return 12;
    KiddosServices::WifiOperation powerChange;
    if (!KiddosServices::setWifiPowerAsync(true, powerChange)) return 13;
    auto powerResult = KiddosServices::WifiOperationResult::Running;
    const auto powerDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (powerResult == KiddosServices::WifiOperationResult::Running &&
           std::chrono::steady_clock::now() < powerDeadline) {
        powerResult = KiddosServices::pollWifiOperation(powerChange);
        if (powerResult == KiddosServices::WifiOperationResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (powerResult != KiddosServices::WifiOperationResult::Succeeded) return 14;

    setenv("KIDDOS_WIFI_TEST_CONNMAN_EXIT", "43", 1);
    KiddosServices::WifiOperation failedPowerChange;
    if (!KiddosServices::setWifiPowerAsync(false, failedPowerChange)) return 17;
    auto failedPowerResult = KiddosServices::WifiOperationResult::Running;
    const auto failedPowerDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (failedPowerResult == KiddosServices::WifiOperationResult::Running &&
           std::chrono::steady_clock::now() < failedPowerDeadline) {
        failedPowerResult = KiddosServices::pollWifiOperation(failedPowerChange);
        if (failedPowerResult == KiddosServices::WifiOperationResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    unsetenv("KIDDOS_WIFI_TEST_CONNMAN_EXIT");
    if (failedPowerResult != KiddosServices::WifiOperationResult::Failed)
        return 18;

    setenv("KIDDOS_WIFI_TEST_FAIL", "1", 1);
    KiddosServices::WifiOperation failedStartup;
    if (!KiddosServices::startWifiServicesAsync(failedStartup)) return 19;
    auto failedStartupResult = KiddosServices::WifiOperationResult::Running;
    const auto failedStartupDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (failedStartupResult == KiddosServices::WifiOperationResult::Running &&
           std::chrono::steady_clock::now() < failedStartupDeadline) {
        failedStartupResult = KiddosServices::pollWifiOperation(failedStartup);
        if (failedStartupResult == KiddosServices::WifiOperationResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    unsetenv("KIDDOS_WIFI_TEST_FAIL");
    if (failedStartupResult != KiddosServices::WifiOperationResult::Failed)
        return 20;

    KiddosServices::WifiTask networkTask;
    std::vector<WifiNetwork> taskNetworks;
    const auto taskStart = std::chrono::steady_clock::now();
    if (!KiddosServices::startWifiNetworkTask(networkTask, helper.string(),
            KiddosServices::WifiTaskKind::Scan)) return 38;
    if (std::chrono::steady_clock::now() - taskStart >=
        std::chrono::milliseconds(100)) return 39;
    auto taskResult = KiddosServices::WifiTaskResult::Running;
    const auto taskDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (taskResult == KiddosServices::WifiTaskResult::Running &&
           std::chrono::steady_clock::now() < taskDeadline) {
        taskResult = KiddosServices::pollWifiNetworkTask(
            networkTask, taskNetworks);
        if (taskResult == KiddosServices::WifiTaskResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (taskResult != KiddosServices::WifiTaskResult::Succeeded ||
        taskNetworks.size() != 1 || !taskNetworks[0].saved ||
        !taskNetworks[0].autoConnect ||
        taskNetworks[0].name != "Family Network") return 40;

    KiddosServices::WifiMonitor monitor;
    KiddosServices::WifiObservation observation;
    const auto monitorStart = std::chrono::steady_clock::now();
    if (!KiddosServices::startWifiMonitor(monitor, helper.string())) return 41;
    if (std::chrono::steady_clock::now() - monitorStart >=
        std::chrono::milliseconds(100)) return 42;
    auto monitorResult = KiddosServices::WifiMonitorResult::Running;
    const auto monitorDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (monitorResult == KiddosServices::WifiMonitorResult::Running &&
           std::chrono::steady_clock::now() < monitorDeadline) {
        monitorResult = KiddosServices::pollWifiMonitor(monitor, observation);
        if (monitorResult == KiddosServices::WifiMonitorResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (monitorResult != KiddosServices::WifiMonitorResult::Ready ||
        !observation.technologyFound || !observation.powered ||
        observation.connectionState != "online" ||
        observation.networkName != "Family Network" ||
        observation.ipv4 != "192.168.1.8" || !observation.autoConnect)
        return 43;
    KiddosServices::cancelWifiMonitor(monitor);

    const auto slowHelper = root / "slow-wifi-helper.py";
    {
        std::ofstream script(slowHelper);
        script << "import time\ntime.sleep(5)\n";
    }
    KiddosServices::WifiTask timeoutTask;
    std::vector<WifiNetwork> timeoutNetworks;
    if (!KiddosServices::startWifiNetworkTask(timeoutTask,
            slowHelper.string(), KiddosServices::WifiTaskKind::List,
            {}, std::chrono::milliseconds(40))) return 48;
    auto timeoutResult = KiddosServices::WifiTaskResult::Running;
    const auto timeoutDeadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(2);
    while (timeoutResult == KiddosServices::WifiTaskResult::Running &&
           std::chrono::steady_clock::now() < timeoutDeadline) {
        timeoutResult = KiddosServices::pollWifiNetworkTask(
            timeoutTask, timeoutNetworks);
        if (timeoutResult == KiddosServices::WifiTaskResult::Running)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (timeoutResult != KiddosServices::WifiTaskResult::TimedOut) return 49;

    std::ifstream diagnosticFile(diagnosticLog);
    const std::string diagnosticText(
        (std::istreambuf_iterator<char>(diagnosticFile)),
        std::istreambuf_iterator<char>());
    if (diagnosticText.find("test persistent diagnostic event") ==
            std::string::npos ||
        diagnosticText.find("service-start request stage=firewall") ==
            std::string::npos ||
        diagnosticText.find("systemd-start child-exit stage=0 exit=42") ==
            std::string::npos ||
        diagnosticText.find("radio-command child-exit stage=0 exit=43") ==
            std::string::npos ||
        diagnosticText.find("radio-command child-exit stage=0 exit=0") ==
            std::string::npos)
        return 21;

    std::ifstream callsFile(calls);
    const std::string callsText((std::istreambuf_iterator<char>(callsFile)),
                                std::istreambuf_iterator<char>());
    if (callsText.find("--quiet start iptables.service") == std::string::npos ||
        callsText.find("--quiet start dbus.service network-base.service connman.service") ==
            std::string::npos ||
        diagnosticText.find("service-start request stage=network units=") ==
            std::string::npos ||
        callsText.find("kiddos-wifi-policy.service") == std::string::npos ||
        callsText.find("rpp-wireless-health.timer") == std::string::npos ||
        callsText.find("kiddos-identity.service sshd.service") == std::string::npos ||
        callsText.find("enable wifi") == std::string::npos)
        return 6;

    const auto result = KiddosServices::loadWifiNetworks(helper.string(), false);
    if (!result.success() || result.networks.size() != 1) return 2;
    const auto& network = result.networks.front();
    if (network.name != "Family Network" || network.strength != 74 ||
        network.security != "secured" || network.state != "online" ||
        !network.saved || !network.autoConnect) return 3;
    if (KiddosServices::forgetWifiNetwork(
            helper.string(), "/net/connman/service/ethernet_bad")) return 4;

    (void)KiddosServices::readWifiInterfaceInfo();
    unsetenv("KIDDOS_WIFI_SYSTEMCTL");
    unsetenv("KIDDOS_WIFI_TEST_CALLS");
    unsetenv("KIDDOS_WIFI_TEST_CONNMAN_STATE");
    unsetenv("KIDDOS_WIFI_CONNMANCTL");
    unsetenv("KIDDOS_WIFI_DIAGNOSTICS_DIR");
    std::filesystem::remove_all(root);
    std::cout << "PASS: Wi-Fi startup, asynchronous tasks, state stream, retry model, and saved-network metadata\n";
    return 0;
}
