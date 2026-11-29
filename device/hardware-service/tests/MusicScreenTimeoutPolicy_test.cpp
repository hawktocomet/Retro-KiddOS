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
              !policy.active() && !policy.screenOff(),
              "inactive service never dims screen");
    }

    {
        Policy policy;
        policy.musicActive(start);
        check(policy.update(start + 14999ms) == Policy::Action::None &&
              !policy.screenOff(),
              "screen remains on before 15 seconds");
        check(policy.update(start + 15s) == Policy::Action::TurnScreenOff &&
              policy.screenOff(),
              "screen turns off at 15 seconds");
        check(policy.update(start + 16s) == Policy::Action::None &&
              policy.screenOff(),
              "screen-off state does not repeat actions");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.heartbeat(start + 10s);
        check(policy.update(start + 15s) == Policy::Action::TurnScreenOff,
              "heartbeat does not reset inactivity timer");
        check(policy.active(),
              "heartbeat keeps music session active");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.physicalActivity(start + 19s);
        policy.heartbeat(start + 19s);
        check(policy.update(start + 20s) == Policy::Action::None &&
              policy.active(),
              "heartbeat renews active lease");
        check(policy.update(start + 33s) == Policy::Action::None &&
              policy.active() && !policy.screenOff(),
              "heartbeat does not itself cause screen dimming");
        check(policy.update(start + 34s) == Policy::Action::TurnScreenOff &&
              policy.active(),
              "inactivity still dims screen during renewed lease");
        check(policy.update(start + 39s) == Policy::Action::TurnScreenOn &&
              !policy.active() && !policy.screenOff(),
              "expired lease restores a dimmed screen");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.update(start + 15s);
        check(policy.physicalActivity(start + 16s) ==
                  Policy::Action::TurnScreenOn &&
              !policy.screenOff(),
              "physical input wakes screen");
        policy.heartbeat(start + 19s);
        policy.heartbeat(start + 24s);
        policy.heartbeat(start + 29s);
        check(policy.update(start + 30s) == Policy::Action::None,
              "physical input resets inactivity timer");
        check(policy.update(start + 31s) ==
                  Policy::Action::TurnScreenOff,
              "screen dims again after 15 seconds without activity");
    }

    {
        Policy policy;
        policy.musicActive(start);
        policy.update(start + 15s);
        check(policy.musicInactive() == Policy::Action::TurnScreenOn &&
              !policy.active() && !policy.screenOff(),
              "leaving music restores screen");
    }

    {
        Policy policy;
        policy.musicActive(start);
        check(policy.physicalActivity(start + 5s) ==
                  Policy::Action::None,
              "activity while screen is on does not request wake");
        policy.heartbeat(start + 19s);
        check(policy.update(start + 19s) == Policy::Action::None,
              "activity while screen is on resets timeout");
        check(policy.update(start + 20s) ==
                  Policy::Action::TurnScreenOff,
              "activity is followed by a fresh 15-second timeout");
    }

    if (failures) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "All music screen timeout policy tests passed.\n";
    return EXIT_SUCCESS;
}
