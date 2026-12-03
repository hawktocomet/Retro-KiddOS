// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerCatalog.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace KiddosMultiplayer {

inline constexpr std::uint16_t NetplayPort = 55435;
inline constexpr const char* NetplayOverridePath = "/tmp/kiddos_netplay.cfg";

std::string buildNetplayOverrideConfig();
bool writeNetplayOverrideFile(
    const std::string& path = NetplayOverridePath);
std::vector<std::string> buildLaunchArguments(
    const GameDefinition& game,
    bool host,
    const std::string& hostIp = "10.0.0.1",
    const std::string& configPath = NetplayOverridePath);
bool hasListeningPortInProcNetTcp(
    std::istream& tcpStream, std::uint16_t port);
bool waitForTcpPortReady(
    const std::string& hostIp,
    std::uint16_t port,
    std::chrono::milliseconds timeout);

bool launchGame(const GameDefinition& game, bool host,
                const std::function<void()>& onHostReady = {},
                const std::string& hostIp = "10.0.0.1");

} // namespace KiddosMultiplayer
