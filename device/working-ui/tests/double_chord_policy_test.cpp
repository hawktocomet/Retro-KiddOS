// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../input/DoubleChordPolicy.hpp"

#include <cstdlib>
#include <iostream>
#include <chrono>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) {
        std::cout << "PASS: " << description << '\n';
    } else {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}
}

int main() {
    using Policy = KiddosInput::DoubleChordPolicy;
    using namespace std::chrono;

    KiddosInput::PocketChordInputGate pocketGate;
    pocketGate.setLocked(true);
    check(pocketGate.shouldDiscardEvents(true),
          "pocket lock consumes chord input");
    check(pocketGate.shouldDiscardEvents(true),
          "chord stays consumed for the full pocket lock");
    pocketGate.setLocked(false);
    check(pocketGate.shouldDiscardEvents(true),
          "first unlocked poll drains presses buffered while locked");
    check(!pocketGate.shouldDiscardEvents(true),
          "fresh chord input is accepted after the unlock drain");

    Policy policy;
    const auto start = Policy::Clock::time_point{};

    check(!policy.update(false, true, start),
          "one button alone does not trigger chord");
    check(!policy.update(true, true, start + milliseconds(10)),
          "first complete chord is detected but does not exit");
    check(!policy.update(true, true, start + milliseconds(20)),
          "held chord does not repeat");
    check(!policy.update(false, true, start + milliseconds(30)),
          "releasing only one button does not rearm chord");
    check(!policy.update(false, false, start + milliseconds(40)),
          "both buttons released rearms chord");
    check(policy.update(true, true, start + milliseconds(100)),
          "second chord within 1500ms confirms exit");

    check(!policy.update(false, false, start + milliseconds(110)),
          "release after confirmed chord rearms detector");
    check(!policy.update(true, true, start + milliseconds(200)),
          "new first chord starts a fresh sequence");
    check(!policy.update(false, false, start + milliseconds(210)),
          "release between new chords");
    check(!policy.update(true, true, start + milliseconds(1800)),
          "second chord after 1500ms starts a new sequence");
    check(!policy.update(false, false, start + milliseconds(1810)),
          "release after expired sequence");
    check(policy.update(true, true, start + milliseconds(1900)),
          "third chord within new window confirms exit");

    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "PASS: DoubleChordPolicy tests\n";
    return EXIT_SUCCESS;
}
