// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerCatalog.hpp"
#include "MultiplayerNetwork.hpp"

#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace KiddosMultiplayer {

enum class SessionState {
    Idle,
    Searching,
    Hosting,
    Joining,
    Connected,
    Failed
};

struct SessionStatus {
    SessionState state = SessionState::Idle;
    unsigned int playerNumber = 0;
    unsigned int connectedPlayers = 0;
    std::string message = "PRESS R TO PLAY TOGETHER";
    std::vector<GameDefinition> sharedGames;
    std::size_t selectedIndex = 0;
};

class MultiplayerSession {
public:
    MultiplayerSession() = default;
    ~MultiplayerSession();

    MultiplayerSession(const MultiplayerSession&) = delete;
    MultiplayerSession& operator=(const MultiplayerSession&) = delete;

    void start();
    void stop();
    SessionStatus status() const;
    void moveSelection(int direction);
    bool launchSelected();
    std::optional<GameDefinition> takeLaunchRequest();
    void markHostReady();
    void cancelHostLaunch();
    void setGameplayActive(bool active);
    bool isRunning() const;
    std::string hostAddress() const { return "10.0.0.1"; }

private:
    void run();
    void publish(SessionState state, unsigned int playerNumber,
                 unsigned int connectedPlayers, const std::string& message);

    mutable std::mutex mutex_;
    SessionStatus status_;
    std::string requestedLaunchId_;
    std::optional<GameDefinition> pendingLaunch_;
    std::optional<GameDefinition> preparedLaunch_;
    std::atomic<bool> hostReadyRequested_{false};
    std::atomic<bool> cancelLaunchRequested_{false};
    std::atomic<bool> gameplayActive_{false};
    std::atomic<bool> workerRunning_{false};
    std::atomic<bool> stopRequested_{false};
    std::thread worker_;
    DirectLinkSession link_;
};

} // namespace KiddosMultiplayer
