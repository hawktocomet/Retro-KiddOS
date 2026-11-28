// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../security/PinWorkflow.hpp"

class UI;

namespace KiddosApp {

class PinScreenController {
public:
    explicit PinScreenController(KiddosPin::PinWorkflow& workflow);

    void beginUnlock(UI& ui);
    void beginChange(UI& ui);
    void cancelChange();

    KiddosPin::WorkflowResult submit(UI& ui);

    bool isChanging() const;
    void adjustDigit(int delta);
    void setDigit(int value);
    void moveCursor(int delta);

    const char* digits() const;
    int position() const;
    bool hasError() const;

private:
    void refreshPrompt(UI& ui);

    KiddosPin::PinWorkflow& workflow_;
};

} // namespace KiddosApp
