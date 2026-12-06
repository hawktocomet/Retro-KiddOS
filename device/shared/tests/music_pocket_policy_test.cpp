// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../MusicPocketPolicy.hpp"

#include <cstdlib>
#include <iostream>

using Policy = KiddosControl::MusicPocketPolicy;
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
    Policy policy;

    check(policy.observePowerKey(1, start) == Policy::Action::None,
          "power key outside music has no KiddOS action");
    policy.beginMusicSession();
    check(policy.observePowerKey(1, start) == Policy::Action::None &&
          policy.observePowerKey(0, start + 250ms) ==
              Policy::Action::EnterPocket && !policy.pocketed(),
          "short power press enters Pocket Mode");
    policy.setPocketed(true);

    check(Policy::allowsJoystickButton(policy.pocketed(), 4) &&
          Policy::allowsJoystickButton(policy.pocketed(), 5),
          "previous and next shoulder buttons stay available while pocketed");
    check(!Policy::allowsJoystickButton(policy.pocketed(), 0) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 1) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 2) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 3) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 8) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 9) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 10) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 11) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 13) &&
          !Policy::allowsHatMotion(policy.pocketed()),
          "face buttons, start and D-pad are filtered while pocketed");

    check(policy.observePowerKey(1, start + 1s) == Policy::Action::None &&
          policy.observePowerKey(0, start + 1250ms) ==
              Policy::Action::RestoreDisplay && policy.pocketed(),
          "next short power press restores the display");
    policy.setPocketed(false);

    policy.observePowerKey(1, start + 2s);
    policy.setPocketed(true);
    check(policy.poll(start + 3500ms) == Policy::Action::RequestPowerAction &&
          policy.pocketed(),
          "long hold requests the configured power action once");
    check(policy.poll(start + 4s) == Policy::Action::None &&
          policy.observePowerKey(0, start + 4s) == Policy::Action::None,
          "long hold does not repeat or toggle on release");

    policy.setPocketed(false);
    policy.observePowerKey(1, start + 5s);
    check(policy.observePowerKey(0, start + 5250ms) ==
              Policy::Action::EnterPocket,
          "a later brief press can pocket again");
    policy.setPocketed(true);
    check(policy.endMusicSession() == Policy::Action::RestoreDisplay &&
          !policy.active() && policy.pocketed(),
          "music exit ends interception and retains pending display restoration");
    policy.resetAfterServiceRestart();
    check(!policy.active() && !policy.pocketed(),
          "service restart clears stale pocket state after safe startup restore");

    policy.beginMusicSession();
    policy.observePowerKey(1, start + 6s);
    policy.observePowerKey(0, start + 6250ms);
    policy.resetAfterServiceRestart();
    check(!policy.active() && !policy.pocketed(),
          "service restart resets interception and pocket state");
    check(policy.observePowerKey(1, start + 7s) == Policy::Action::None,
          "service restart leaves power key behavior unclaimed");

    if (failures) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All music pocket policy tests passed.\n";
    return EXIT_SUCCESS;
}
