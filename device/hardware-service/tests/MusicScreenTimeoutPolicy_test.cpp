// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../MusicScreenTimeoutPolicy.hpp"

#include <cstdlib>
#include <iostream>

using Policy = kiddos::MusicScreenTimeoutPolicy;
using namespace std::chrono_literals;

namespace {
int failures = 0;

void check(bool condition, const char* name) {
    if (condition) {
        std::cout << "PASS: " << name << '\n';
    } else {
        std::cerr << "FAIL: " << name << '\n';
        ++failures;
    }
}
}

int main() {
    const Policy::TimePoint start{};

    {
        Policy policy;
        check(policy.update(start + 30s) == Policy::Action::None &&
                  !policy.active() && !policy.screenSuppressed(),
              "inactive service never dims the display");
    }

    {
        Policy policy;
        policy.musicActive(start);
        check(policy.update(start + 9999ms) == Policy::Action::None &&
                  !policy.screenDimmed(),
              "display remains at normal brightness before ten seconds");
        check(policy.update(start + 10s) == Policy::Action::DimScreen &&
                  policy.screenDimmed() && !policy.screenOff(),
              "music inactivity dims at ten seconds");
        check(policy.update(start + 14999ms) == Policy::Action::None &&
                  policy.screenDimmed(),
              "display remains dimmed before fifteen seconds");
        check(policy.update(start + 15s) == Policy::Action::TurnScreenOff &&
                  policy.screenOff(),
              "backlight powers off at fifteen seconds");
        check(policy.update(start + 16s) == Policy::Action::None &&
                  policy.screenOff(),
              "powered-off state does not repeat actions");
    }

    {
        Policy policy;
        policy.musicActive(start);
        check(policy.update(start + 10s) == Policy::Action::DimScreen,
              "prepares dim state before activity wake test");
        check(policy.physicalActivity(start + 11s) ==
                  Policy::Action::TurnScreenOn &&
                  !policy.screenSuppressed(),
              "physical activity wakes a dimmed display");
        policy.heartbeat(start + 20s);
        check(policy.update(start + 20s) == Policy::Action::None,
              "activity resets the inactivity timeout");
        policy.heartbeat(start + 21s);
        check(policy.update(start + 21s) == Policy::Action::DimScreen,
              "display dims ten seconds after renewed inactivity");
        policy.actionSucceeded(Policy::Action::DimScreen);
        policy.heartbeat(start + 26s);
        check(policy.update(start + 26s) == Policy::Action::TurnScreenOff,
              "display powers off fifteen seconds after renewed inactivity");
        policy.heartbeat(start + 27s);
        check(policy.physicalActivity(start + 27s) ==
                  Policy::Action::TurnScreenOn &&
                  !policy.screenSuppressed(),
              "physical activity wakes a dimmed/off display policy state");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.heartbeat(start + 10s);
        check(policy.update(start + 10s) == Policy::Action::DimScreen,
              "heartbeat does not reset display inactivity");
        check(policy.active(), "heartbeat keeps the music session active");
        policy.actionSucceeded(Policy::Action::DimScreen);
        policy.heartbeat(start + 19s);
        check(policy.update(start + 19s) == Policy::Action::TurnScreenOff,
              "refreshed heartbeat still allows off timeout at fifteen seconds");
        policy.actionSucceeded(Policy::Action::TurnScreenOff);
        check(policy.update(start + 39s) == Policy::Action::TurnScreenOn &&
                  !policy.active() && !policy.screenSuppressed(),
              "expired music heartbeat requests safe display restoration");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.update(start + 10s);
        check(policy.musicInactive() == Policy::Action::TurnScreenOn &&
                  !policy.active() && !policy.screenSuppressed(),
              "leaving music while dimmed restores the display");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.update(start + 10s);
        policy.actionSucceeded(Policy::Action::DimScreen);
        policy.update(start + 15s);
        check(policy.musicInactive() == Policy::Action::TurnScreenOn &&
                  !policy.active() && !policy.screenSuppressed(),
              "leaving music while powered off requests restoration");
    }

    {
        Policy policy;
        policy.musicActive(start);
        check(policy.update(start + 10s) == Policy::Action::DimScreen,
              "failed dim action is returned initially");
        policy.actionFailed(Policy::Action::DimScreen, start + 10s);
        check(policy.update(start + 10500ms) == Policy::Action::None &&
                  policy.update(start + 11s) == Policy::Action::DimScreen,
              "failed dim retries after a bounded delay");
    }

    if (failures) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "All music screen timeout policy tests passed.\n";
    return EXIT_SUCCESS;
}
