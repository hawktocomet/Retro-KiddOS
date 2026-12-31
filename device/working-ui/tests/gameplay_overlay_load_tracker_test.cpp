// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameplayOverlayLoadTracker.hpp"

#include <chrono>
#include <iostream>

int main() {
    using Tracker = KiddosGames::GameplayOverlayLoadTracker;
    const auto start = Tracker::TimePoint{};
    Tracker tracker(start);
    if (!tracker.shouldCheck(start) || tracker.shouldCheck(
            start + std::chrono::milliseconds(10))) {
        std::cerr << "overlay map reads must be throttled while the loader starts\n";
        return 1;
    }
    if (tracker.observe(start + std::chrono::milliseconds(10), false) !=
        Tracker::State::Waiting) {
        std::cerr << "an early missing map must remain provisional\n";
        return 2;
    }
    if (tracker.shouldCheck(start + std::chrono::milliseconds(49))) {
        std::cerr << "a check cannot be repeated before its 50ms interval\n";
        return 3;
    }
    if (!tracker.shouldCheck(start + std::chrono::milliseconds(50)) ||
        tracker.observe(start + std::chrono::milliseconds(50), true) !=
            Tracker::State::Loaded) {
        std::cerr << "a late preload map must activate the themed card\n";
        return 4;
    }

    Tracker absent(start);
    if (absent.observe(start + std::chrono::seconds(2), false) !=
            Tracker::State::Waiting ||
        absent.observe(start + std::chrono::seconds(3), false) !=
            Tracker::State::Unavailable) {
        std::cerr << "a genuinely absent hook must reach bounded fallback\n";
        return 5;
    }
    std::cout << "PASS: late RetroArch preload maps activate themed overlays; absent hooks time out safely\n";
    return 0;
}
