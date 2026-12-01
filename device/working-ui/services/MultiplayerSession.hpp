// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerNetwork.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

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

private:
    void run();
    void publish(SessionState state, unsigned int playerNumber,
                 unsigned int connectedPlayers, const std::string& message);

    mutable std::mutex mutex_;
    SessionStatus status_;
    std::atomic<bool> stopRequested_{false};
    std::thread worker_;
    DirectLinkSession link_;
};

} // namespace KiddosMultiplayer
