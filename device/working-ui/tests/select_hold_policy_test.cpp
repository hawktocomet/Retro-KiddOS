// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../input/SelectHoldMonitor.hpp"

#include <cassert>
#include <chrono>

int main() {
    using Policy = KiddosInput::SelectHoldPolicy;
    using namespace std::chrono_literals;
    const Policy::TimePoint start{};
    Policy policy;
    input_event select{};
    select.type = EV_KEY;
    select.code = Policy::selectEventCode;
    select.value = 1;
    policy.observeEvent(select, start);
    assert(policy.selectDown());
    assert(policy.progressPercent(start + 500ms) == 25);
    assert(!policy.pollHomeRequest(start + 1999ms));
    assert(policy.pollHomeRequest(start + 2000ms));
    assert(!policy.pollHomeRequest(start + 2400ms));
    assert(policy.triggered());

    select.value = 2;
    policy.observeEvent(select, start + 2500ms);
    assert(policy.selectDown());
    assert(!policy.pollHomeRequest(start + 2600ms));

    select.value = 0;
    policy.observeEvent(select, start + 2700ms);
    assert(!policy.selectDown());
    assert(!policy.triggered());

    select.value = 1;
    policy.observeEvent(select, start + 3000ms);
    assert(!policy.pollHomeRequest(start + 4999ms));
    assert(policy.pollHomeRequest(start + 5000ms));

    Policy shortPress;
    select.value = 1;
    shortPress.observeEvent(select, start);
    select.value = 0;
    shortPress.observeEvent(select, start + 400ms);
    assert(!shortPress.pollHomeRequest(start + 3000ms));

    Policy simultaneous;
    select.value = 1;
    simultaneous.observeEvent(select, start);
    input_event startButton{};
    startButton.type = EV_KEY;
    startButton.code = BTN_TRIGGER_HAPPY2;
    startButton.value = 1;
    simultaneous.observeEvent(startButton, start + 10ms);
    assert(simultaneous.pollHomeRequest(start + 2000ms));

    assert(KiddosInput::selectHoldProgressMessage(0) ==
           "HOLD SELECT FOR HOME  [----------]");
    assert(KiddosInput::selectHoldProgressMessage(50) ==
           "HOLD SELECT FOR HOME  [#####-----]");
    assert(KiddosInput::selectHoldProgressMessage(100) ==
           "HOLD SELECT FOR HOME  [##########]");
    assert(KiddosInput::selectHoldProgressMessage(150) ==
           "HOLD SELECT FOR HOME  [##########]");

    KiddosInput::SelectHoldMonitor monitor;
    assert(!monitor.selectDown());
    assert(!monitor.triggered());
    assert(!monitor.anyButtonDown());
}
