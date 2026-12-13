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
    const auto writeHardware = [&](int value, const char* reason) {
        writes.push_back("brightness=" + std::to_string(value) + ":" + reason);
        return true;
    };
    const auto setPower = [&](int value, const char* reason) {
        writes.push_back("power=" + std::to_string(value) + ":" + reason);
        return true;
    };
    const auto writeLogical = [&](int value, const char* reason) {
        writes.push_back("logical=" + std::to_string(value) + ":" + reason);
        return true;
    };

    check(kiddos::applyMusicScreenTimeoutAction(
              Action::DimScreen, false, 63, writeHardware, setPower,
              writeLogical) &&
              writes == std::vector<std::string>{
                  "brightness=1:music inactivity dim"},
          "ten-second action dims below normal brightness without losing saved value");

    writes.clear();
    check(kiddos::applyMusicScreenTimeoutAction(
              Action::TurnScreenOff, false, 63, writeHardware, setPower,
              writeLogical) &&
              writes == std::vector<std::string>{
                  "power=4:music inactivity Pocket Mode"},
          "fifteen-second action powers off backlight without rewriting brightness");

    writes.clear();
    check(kiddos::applyMusicScreenTimeoutAction(
              Action::TurnScreenOn, true, 63, writeHardware, setPower,
              writeLogical) &&
              writes == std::vector<std::string>{
                  "logical=63:music screen wake/restore",
                  "power=0:music screen wake/restore"},
          "wake restores saved brightness before unblanking even while pocket locked");

    writes.clear();
    check(kiddos::applyMusicScreenTimeoutAction(
              Action::TurnScreenOff, true, 63, writeHardware, setPower,
              writeLogical) && writes.empty(),
          "manual Pocket Mode does not repeat automatic screen-off writes");

    writes.clear();
    check(!kiddos::mayWriteBrightnessForLimitChange(true, false) &&
              !kiddos::mayWriteBrightnessForLimitChange(false, true) &&
              kiddos::mayWriteBrightnessForLimitChange(false, false),
          "parent limit changes avoid overwriting dimmed or locked display state");

    if (failures) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "All music pocket display policy tests passed.\n";
    return EXIT_SUCCESS;
}
