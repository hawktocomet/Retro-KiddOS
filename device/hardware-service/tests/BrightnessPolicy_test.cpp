// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../BrightnessPolicy.hpp"

#include <cstdio>

namespace {
int failures = 0;

void check(const char* name, int actual, int expected) {
    if (actual == expected) {
        std::printf("PASS: %s\n", name);
    } else {
        std::printf("FAIL: %s (expected %d, got %d)\n",
                    name, expected, actual);
        ++failures;
    }
}
}

int main() {
    using kiddos::adjustBrightness;
    using kiddos::brightnessPercentToHardware;
    using kiddos::clampBrightnessToMaximum;
    using kiddos::hardwareBrightnessToPercent;
    using kiddos::normalizeBrightness;

    check("up advances one logical step", adjustBrightness(50, 16), 60);
    check("down descends one logical step", adjustBrightness(50, 17), 40);
    check("legacy 51 up normalizes before increment", adjustBrightness(51, 16), 60);
    check("legacy 61 down normalizes before decrement", adjustBrightness(61, 17), 50);
    check("up clamps at 100", adjustBrightness(100, 16), 100);
    check("down clamps at 10 without turning screen off",
          adjustBrightness(10, 17), 10);
    check("ignores unrelated button", adjustBrightness(50, 3), 50);
    check("normalizes legacy value 51 to 50", normalizeBrightness(51), 50);
    check("normalizes legacy value 61 to 60", normalizeBrightness(61), 60);
    check("normalizes low values to 10", normalizeBrightness(1), 10);
    check("normalizes high values to 100", normalizeBrightness(99), 100);
    check("maps 10 percent to hardware range", brightnessPercentToHardware(10, 99), 10);
    check("maps 60 percent to hardware range", brightnessPercentToHardware(60, 99), 59);
    check("maps 100 percent to hardware maximum", brightnessPercentToHardware(100, 99), 99);
    check("keeps minimum above hardware off", brightnessPercentToHardware(10, 7), 1);
    check("maps hardware 51 to logical 50", hardwareBrightnessToPercent(51, 99), 50);
    check("maps hardware 61 to logical 60", hardwareBrightnessToPercent(61, 99), 60);
    check("maps legacy hardware minimum to logical 10", hardwareBrightnessToPercent(1, 99), 10);
    check("lowering the maximum immediately clamps current brightness",
          clampBrightnessToMaximum(80, 50), 50);
    check("raising the maximum does not increase current brightness",
          clampBrightnessToMaximum(40, 80), 40);
    check("maximum and current brightness remain on supported steps",
          clampBrightnessToMaximum(57, 49), 50);

    if (failures != 0) {
        std::printf("%d test(s) failed.\n", failures);
        return 1;
    }

    std::puts("All brightness policy tests passed.");
    return 0;
}
