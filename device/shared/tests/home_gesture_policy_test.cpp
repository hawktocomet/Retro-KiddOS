// SPDX-License-Identifier: GPL-3.0-or-later

#include "../HomeGesturePolicy.hpp"

#include <cstdio>

namespace {
int failures = 0;
void check(const char* name, bool condition) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition) ++failures;
}
}

int main() {
    using Policy = KiddosControl::HomeGesturePolicy;
    using namespace std::chrono_literals;
    const auto base = Policy::TimePoint{};

    Policy shortPress;
    shortPress.observe(312, 1, base);
    shortPress.observe(312, 0, base + 500ms);
    check("short inward press does not request Home",
          !shortPress.poll(base + 2s));

    Policy held;
    held.observe(312, 1, base);
    held.observe(312, 2, base + 1200ms);
    check("kernel repeat does not complete Home gesture",
          !held.poll(base + 1300ms));
    held.observe(312, 0, base + 1300ms);
    check("one-second hold requests Home after release settle",
          !held.poll(base + 1500ms) && held.poll(base + 1550ms));

    Policy directionDuringHold;
    directionDuringHold.observe(312, 1, base);
    const bool swallowedDuringHold =
        directionDuringHold.observe(708, 1, base + 700ms);
    directionDuringHold.observe(312, 0, base + 1200ms);
    check("brightness Up during inward hold cancels Home",
          !directionDuringHold.poll(base + 2s));
    check("coupled brightness Up during inward hold is consumed",
          swallowedDuringHold);

    Policy directionAfterRelease;
    directionAfterRelease.observe(312, 1, base);
    directionAfterRelease.observe(312, 0, base + 1200ms);
    const bool swallowedDuringSettle =
        directionAfterRelease.observe(709, 1, base + 1300ms);
    check("brightness Down in settle window cancels Home",
          !directionAfterRelease.poll(base + 2s));
    check("coupled brightness Down in settle window is consumed",
          swallowedDuringSettle);

    Policy recentDirection;
    recentDirection.observe(708, 1, base);
    recentDirection.observe(708, 0, base + 100ms);
    recentDirection.observe(312, 1, base + 200ms);
    recentDirection.observe(312, 0, base + 1500ms);
    check("recent brightness adjustment cancels an ambiguous inward hold",
          !recentDirection.poll(base + 2s));

    Policy repeatedDirection;
    repeatedDirection.observe(312, 1, base);
    repeatedDirection.observe(709, 2, base + 900ms);
    repeatedDirection.observe(312, 0, base + 1200ms);
    check("brightness repeat during inward hold cancels Home",
          !repeatedDirection.poll(base + 2s));

    Policy valueRepeat;
    valueRepeat.observe(312, 1, base);
    valueRepeat.observe(312, 2, base + 1100ms);
    valueRepeat.observe(312, 0, base + 1200ms);
    check("repeat event is ignored while physical hold is continuous",
          !valueRepeat.poll(base + 1400ms) &&
          valueRepeat.poll(base + 1500ms));

    Policy lockedPending;
    lockedPending.observe(312, 1, base);
    lockedPending.observe(312, 0, base + 1200ms);
    lockedPending.reset();
    check("pocket lock cancels an already pending Home exit",
          !lockedPending.poll(base + 2s));

    Policy lockedHeld;
    lockedHeld.observe(312, 1, base);
    lockedHeld.reset();
    lockedHeld.observe(312, 0, base + 2s);
    check("unlock release cannot complete a Home hold started while locked",
          !lockedHeld.poll(base + 3s));

    KiddosControl::MuteDebouncePolicy mute;
    check("first mute press is accepted", mute.acceptPress(base));
    check("bounce inside debounce interval is ignored",
          !mute.acceptPress(base + 100ms));
    check("later independent mute press is accepted",
          mute.acceptPress(base + 400ms));
    return failures == 0 ? 0 : 1;
}
