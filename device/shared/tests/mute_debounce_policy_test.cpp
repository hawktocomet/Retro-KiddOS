// SPDX-License-Identifier: GPL-3.0-or-later

#include "../MuteDebouncePolicy.hpp"

#include <cstdio>

int main() {
    using Policy = KiddosControl::MuteDebouncePolicy;
    using namespace std::chrono_literals;
    const auto base = Policy::TimePoint{};
    Policy mute;
    if (!mute.acceptPress(base)) return 1;
    if (mute.acceptPress(base + 100ms)) return 1;
    if (!mute.acceptPress(base + 400ms)) return 1;
    std::puts("PASS: mute debounce behavior");
    return 0;
}
