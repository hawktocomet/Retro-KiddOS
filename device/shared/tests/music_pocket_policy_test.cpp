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

    {
        Policy traced;
        traced.beginMusicSession();
        const auto press = traced.observePowerKeyDetailed(1, start);
        const auto repeat = traced.observePowerKeyDetailed(2, start + 100ms);
        const auto release = traced.observePowerKeyDetailed(0, start + 250ms);
        check(press.decision == Policy::PowerKeyDecision::PressStarted &&
              repeat.decision == Policy::PowerKeyDecision::KernelRepeat &&
              release.decision ==
                  Policy::PowerKeyDecision::ShortPressAcceptedEnter &&
              release.action == Policy::Action::EnterPocket &&
              release.pressDuration == 250ms,
              "diagnostic observations report press, repeat, and accepted release");
        traced.setPocketed(true);

        traced.observePowerKeyDetailed(1, start + 500ms);
        const auto suppressed = traced.observePowerKeyDetailed(
            0, start + 700ms);
        check(suppressed.decision ==
                  Policy::PowerKeyDecision::ShortPressGuardSuppressed &&
              suppressed.action == Policy::Action::None &&
              suppressed.guardElapsed == 450ms && traced.pocketed(),
              "diagnostic observation reports existing one-second suppression");

        traced.observePowerKeyDetailed(1, start + 1300ms);
        const auto restored = traced.observePowerKeyDetailed(
            0, start + 1550ms);
        check(restored.decision ==
                  Policy::PowerKeyDecision::ShortPressAcceptedRestore &&
              restored.action == Policy::Action::RestoreDisplay &&
              restored.guardElapsed == 1300ms,
              "diagnostic observation reports the next accepted restore");
    }

    {
        Policy tracedLongHold;
        tracedLongHold.beginMusicSession();
        tracedLongHold.observePowerKeyDetailed(1, start);
        const auto longHold = tracedLongHold.pollPowerKeyDetailed(start + 1500ms);
        check(longHold.decision == Policy::PowerKeyDecision::LongHoldAction &&
              longHold.action == Policy::Action::RequestPowerAction &&
              longHold.pressDuration == 1500ms,
              "diagnostic observation reports long-hold action and duration");
    }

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
          !Policy::allowsJoystickButton(policy.pocketed(), 12) &&
          !Policy::allowsJoystickButton(policy.pocketed(), 13) &&
          !Policy::allowsHatMotion(policy.pocketed()),
          "face buttons, start and D-pad are filtered while pocketed");
    check(!Policy::allowsMuteToggle(policy.pocketed()) &&
          Policy::allowsMuteToggle(false),
          "inward-rocker mute is disabled only while pocketed");
    check(Policy::allowsSelectHold(false) &&
          !Policy::allowsSelectHold(true),
          "Select hold-to-Home is disabled only during Pocket Mode");
    check(Policy::needsServiceSession(false, true, true) &&
          !Policy::needsServiceSession(false, false, true) &&
          !Policy::needsServiceSession(true, true, false),
          "Pocket Mode retains hardware switch handling after music exits");

    check(policy.observePowerKey(1, start + 1s) == Policy::Action::None &&
          policy.observePowerKey(0, start + 1250ms) ==
              Policy::Action::RestoreDisplay && policy.pocketed(),
          "short power press at the one-second guard boundary restores display");
    policy.setPocketed(false);

    {
        Policy duplicate;
        duplicate.beginMusicSession();
        check(duplicate.observePowerKey(1, start) == Policy::Action::None &&
              duplicate.observePowerKey(0, start + 250ms) ==
                  Policy::Action::EnterPocket,
              "first valid short press enters immediately");
        duplicate.setPocketed(true);

        check(duplicate.observePowerKey(1, start + 500ms) ==
                  Policy::Action::None &&
              duplicate.observePowerKey(0, start + 750ms) ==
                  Policy::Action::None && duplicate.pocketed(),
              "rapid duplicate short cycle is ignored within one second");

        check(duplicate.observePowerKey(1, start + 1250ms) ==
                  Policy::Action::None &&
              duplicate.observePowerKey(0, start + 1500ms) ==
                  Policy::Action::RestoreDisplay && duplicate.pocketed(),
              "next short press restores after the guard expires");
    }

    policy.observePowerKey(1, start + 2s);
    policy.setPocketed(true);
    check(policy.poll(start + 3500ms) == Policy::Action::RequestPowerAction &&
          policy.pocketed(),
          "long hold requests power action even during short-press guard");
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
