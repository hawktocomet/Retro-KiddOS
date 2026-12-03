// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <atomic>
#include <string>

namespace KiddosMultiplayer {

enum class DirectLinkRole {
    Host,
    Client
};

struct DirectLinkConfig {
    DirectLinkRole role = DirectLinkRole::Host;
    std::string interfaceName = "p2p0";
    std::string ssid = "RetroPixelDirect";
    std::string passphrase = "12345678";
    std::string localAddress;
    std::string peerAddress;
    std::string wpaConfig;
};

DirectLinkConfig makeDirectLinkConfig(DirectLinkRole role);
std::string provisionalClientAddress(const std::string& interfaceMac);
bool clientAssociationSawPeer(const std::string& supplicantLog);

// Runtime operations are implemented separately from the configuration
// builder so the latter can be tested on a development host.
struct DirectLinkSession {
    int processId = -1;
    std::string configPath;
    std::string logPath;
    std::string localAddress;
    std::string peerAddress;
    std::string interfaceName;
    bool interfaceWasUp = false;
    bool active = false;
    // Preserve discovery evidence across a failed client association so the
    // caller never treats a seen AP as proof that no host exists.
    bool peerObserved = false;
};

bool startDirectLink(DirectLinkSession& session, DirectLinkRole role,
                     int timeoutMilliseconds = 10000,
                     const std::atomic<bool>* cancel = nullptr);
void stopDirectLink(DirectLinkSession& session);
bool directLinkIsReady(DirectLinkSession& session);

} // namespace KiddosMultiplayer
