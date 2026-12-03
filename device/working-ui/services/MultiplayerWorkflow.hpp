// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerCatalog.hpp"
#include "MultiplayerSession.hpp"

#include <functional>
#include <optional>
#include <string>

namespace KiddosServices {

class MultiplayerWorkflow {
public:
    using LaunchHandler = std::function<bool(
        const KiddosMultiplayer::GameDefinition& game,
        bool host,
        const std::function<void()>& onHostReady,
        const std::string& hostIp)>;

    MultiplayerWorkflow();
    explicit MultiplayerWorkflow(LaunchHandler launchHandler);
    ~MultiplayerWorkflow();

    MultiplayerWorkflow(const MultiplayerWorkflow&) = delete;
    MultiplayerWorkflow& operator=(const MultiplayerWorkflow&) = delete;

    void syncScreen(bool multiplayerScreenActive);
    void stop();
    void moveSelection(int direction);
    bool launchSelected();
    std::optional<KiddosMultiplayer::GameDefinition> takeLaunchRequest();
    KiddosMultiplayer::SessionStatus status() const;
    bool launchGameSession(const KiddosMultiplayer::GameDefinition& game);

private:
    KiddosMultiplayer::MultiplayerSession session_;
    LaunchHandler launchHandler_;
    bool active_ = false;
};

} // namespace KiddosServices
