// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/MusicSeekGesture.hpp"

#include <cstdlib>
#include <iostream>

int main() {
    using Gesture = KiddosApp::MusicSeekGesture;
    using Action = Gesture::Action;
    const auto start = Gesture::Clock::time_point{};
    int failures = 0;
    const auto check = [&](bool ok, const char* message) {
        std::cout << (ok ? "PASS: " : "FAIL: ") << message << '\n';
        if (!ok) ++failures;
    };

    Gesture tap;
    tap.press(-1, start);
    check(tap.poll(start + std::chrono::milliseconds(300)) == Action::None,
          "short press does not begin seeking");
    check(tap.release(start + std::chrono::milliseconds(300)) ==
              Action::PreviousTrack,
          "short left tap changes track only after release");

    Gesture hold;
    hold.press(1, start);
    check(hold.poll(start + std::chrono::milliseconds(449)) == Action::None,
          "hold threshold does not seek early");
    check(hold.poll(start + std::chrono::milliseconds(450)) ==
              Action::SeekForward,
          "right hold starts forward seeking at the threshold");
    check(hold.poll(start + std::chrono::milliseconds(899)) == Action::None,
          "seek repeat is rate limited");
    check(hold.poll(start + std::chrono::milliseconds(900)) ==
              Action::SeekForward,
          "held direction continues seeking at a steady interval");
    check(hold.release(start + std::chrono::milliseconds(1000)) == Action::None,
          "releasing after seeking cannot cause an unwanted track change");

    Gesture cancelled;
    cancelled.press(-1, start);
    cancelled.cancel();
    check(cancelled.release(start + std::chrono::seconds(1)) == Action::None,
          "screen exit cancels a pending directional action");

    return failures == 0 ? 0 : 1;
}
