// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerWorkflow.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

} // namespace

int main() {
    int launchCalls = 0;
    bool nextResult = true;
    bool observedHost = true;
    std::string observedHostIp;
    std::string observedGameId;

    KiddosServices::MultiplayerWorkflow workflow(
        [&](const KiddosMultiplayer::GameDefinition& game,
            bool host,
            const std::function<void()>& onHostReady,
            const std::string& hostIp) {
            ++launchCalls;
            observedGameId = game.id;
            observedHost = host;
            observedHostIp = hostIp;
            if (onHostReady) onHostReady();
            return nextResult;
        });

    const auto initialStatus = workflow.status();
    check(initialStatus.state == KiddosMultiplayer::SessionState::Idle,
          "workflow starts in Idle session state");
    check(!workflow.launchSelected(),
          "cannot launch when no shared game is selected");
    check(!workflow.takeLaunchRequest().has_value(),
          "no pending launch request initially");

    const KiddosMultiplayer::GameDefinition sample{
        "sailormn",
        "Sailor Moon",
        "arcade",
        "/storage/roms/arcade/sailormn.zip",
        "/usr/lib/libretro/fbneo_libretro.so"
    };

    check(workflow.launchGameSession(sample),
          "workflow forwards successful game launch");
    check(launchCalls == 1 && observedGameId == "sailormn",
          "workflow invokes launcher with expected game");
    check(!observedHost && observedHostIp == "10.0.0.1",
          "workflow supplies host IP and non-host role when not hosting");

    nextResult = false;
    check(!workflow.launchGameSession(sample) && launchCalls == 2,
          "workflow propagates launcher failure");

    workflow.syncScreen(false);
    workflow.stop();
    check(workflow.status().state == KiddosMultiplayer::SessionState::Idle,
          "stopping inactive workflow leaves session Idle");

    return failures == 0 ? 0 : 1;
}
