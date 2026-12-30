// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/WifiService.hpp"
#include "../services/WifiOnDemandFlow.hpp"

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
               << "print('/net/connman/service/wifi_family\\tFamily Network\\t"
                  "74\\tsecured\\tonline\\t1')\n";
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
        !network.saved) return 3;
    if (KiddosServices::forgetWifiNetwork(
            helper.string(), "/net/connman/service/ethernet_bad")) return 4;

    (void)KiddosServices::readWifiInterfaceInfo();
    unsetenv("KIDDOS_WIFI_SYSTEMCTL");
    unsetenv("KIDDOS_WIFI_TEST_CALLS");
    unsetenv("KIDDOS_WIFI_TEST_CONNMAN_STATE");
    unsetenv("KIDDOS_WIFI_CONNMANCTL");
    unsetenv("KIDDOS_WIFI_DIAGNOSTICS_DIR");
    std::filesystem::remove_all(root);
    std::cout << "PASS: Wi-Fi service startup, saved-network metadata, and interface information\n";
    return 0;
}
