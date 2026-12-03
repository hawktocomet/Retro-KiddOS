// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerWorkflow.hpp"

#include "MultiplayerLauncher.hpp"

#include <utility>

namespace KiddosServices {

MultiplayerWorkflow::MultiplayerWorkflow()
    : launchHandler_([](const KiddosMultiplayer::GameDefinition& game,
                        bool host,
                        const std::function<void()>& onHostReady,
                        const std::string& hostIp) {
          return KiddosMultiplayer::launchGame(game, host, onHostReady, hostIp);
      }) {}

MultiplayerWorkflow::MultiplayerWorkflow(LaunchHandler launchHandler)
    : launchHandler_(std::move(launchHandler)) {}

MultiplayerWorkflow::~MultiplayerWorkflow() {
    stop();
}

void MultiplayerWorkflow::syncScreen(bool multiplayerScreenActive) {
    if (multiplayerScreenActive) {
        if (!active_) {
            session_.start();
            active_ = true;
        }
        return;
    }

    stop();
}

void MultiplayerWorkflow::stop() {
    if (!active_)
        return;

    session_.stop();
    active_ = false;
}

void MultiplayerWorkflow::moveSelection(int direction) {
    session_.moveSelection(direction);
}

bool MultiplayerWorkflow::launchSelected() {
    return session_.launchSelected();
}

std::optional<KiddosMultiplayer::GameDefinition>
MultiplayerWorkflow::takeLaunchRequest() {
    return session_.takeLaunchRequest();
}

KiddosMultiplayer::SessionStatus MultiplayerWorkflow::status() const {
    return session_.status();
}

bool MultiplayerWorkflow::launchGameSession(
    const KiddosMultiplayer::GameDefinition& game) {
    if (!launchHandler_)
        return false;

    const bool host =
        session_.status().state == KiddosMultiplayer::SessionState::Hosting;
    bool hostSignaledReady = false;

    struct GameplayGuard {
        KiddosMultiplayer::MultiplayerSession& session;
        ~GameplayGuard() { session.setGameplayActive(false); }
    } guard{session_};

    session_.setGameplayActive(true);
    const auto onHostReady = [&]() {
        if (host) {
            hostSignaledReady = true;
            session_.markHostReady();
        }
    };

    const bool launched =
        launchHandler_(game, host, onHostReady, session_.hostAddress());
    if (host && !launched && !hostSignaledReady)
        session_.cancelHostLaunch();

    return launched;
}

} // namespace KiddosServices
