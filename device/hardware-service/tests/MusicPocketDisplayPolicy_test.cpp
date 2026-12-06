// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../MusicPocketDisplayPolicy.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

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
    using Action = kiddos::MusicScreenTimeoutPolicy::Action;
    std::vector<std::string> writes;

    const bool poweredDown = kiddos::requestMusicPocketDisplayOff(
        [&](int value, const char* reason) {
            writes.push_back("power=" + std::to_string(value) + ":" + reason);
            return value == 4;
        });
    check(poweredDown && writes.size() == 1 &&
              writes.front() == "power=4:music Pocket Mode",
          "Pocket Mode requests bl_power=4 without rewriting brightness");

    writes.clear();
    kiddos::applyMusicScreenTimeoutAction(
        Action::TurnScreenOff, true, 63,
        [&](int value, const char* reason) {
            writes.push_back("hardware=" + std::to_string(value) + ":" + reason);
        },
        [&](int value, const char* reason) {
            writes.push_back("logical=" + std::to_string(value) + ":" + reason);
        });
    check(writes.empty(),
          "inactivity timeout does not write brightness while pocketed");

    kiddos::applyMusicScreenTimeoutAction(
        Action::TurnScreenOn, true, 63,
        [&](int value, const char* reason) {
            writes.push_back("hardware=" + std::to_string(value) + ":" + reason);
        },
        [&](int value, const char* reason) {
            writes.push_back("logical=" + std::to_string(value) + ":" + reason);
        });
    check(writes.empty(),
          "timeout lease expiry does not write brightness while pocketed");

    kiddos::applyMusicScreenTimeoutAction(
        Action::TurnScreenOff, false, 63,
        [&](int value, const char* reason) {
            writes.push_back("hardware=" + std::to_string(value) + ":" + reason);
        },
        [&](int value, const char* reason) {
            writes.push_back("logical=" + std::to_string(value) + ":" + reason);
        });
    check(writes.size() == 1 && writes.front() ==
              "hardware=1:music inactivity timeout",
          "ordinary music inactivity dimming remains unchanged");

    writes.clear();
    kiddos::applyMusicScreenTimeoutAction(
        Action::TurnScreenOn, false, 63,
        [&](int value, const char* reason) {
            writes.push_back("hardware=" + std::to_string(value) + ":" + reason);
        },
        [&](int value, const char* reason) {
            writes.push_back("logical=" + std::to_string(value) + ":" + reason);
        });
    check(writes.size() == 1 && writes.front() ==
              "logical=63:music screen wake/restore",
          "ordinary music screen restoration keeps saved brightness");

    check(!kiddos::mayWriteBrightnessForLimitChange(true, false) &&
              !kiddos::mayWriteBrightnessForLimitChange(true, true),
          "parent brightness limit changes do not write brightness while pocketed");
    check(!kiddos::mayWriteBrightnessForLimitChange(false, true) &&
              kiddos::mayWriteBrightnessForLimitChange(false, false),
          "parent limit writes still respect normal screen timeout state");

    if (failures) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All music pocket display policy tests passed.\n";
    return EXIT_SUCCESS;
}
