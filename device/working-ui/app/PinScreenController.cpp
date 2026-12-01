// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "PinScreenController.hpp"

#include "../ui/UI.hpp"

namespace KiddosApp {

PinScreenController::PinScreenController(KiddosPin::PinWorkflow& workflow)
    : workflow_(workflow) {}

void PinScreenController::refreshPrompt(UI& ui) {
    constexpr SDL_Color pinWhite = {245, 248, 255, 255};
    constexpr SDL_Color pinRed = {255, 115, 115, 255};

    destroyText(ui.pinPrompt);
    destroyText(ui.pinError);
    ui.pinPrompt = makeText(ui.renderer, ui.parentLibraryFont,
                            workflow_.prompt(), pinWhite);
    ui.pinError = makeText(ui.renderer, ui.parentLibraryFont,
                           workflow_.feedback(), pinRed);
}

void PinScreenController::beginUnlock(UI& ui) {
    workflow_.beginUnlock();
    refreshPrompt(ui);
}

void PinScreenController::beginChange(UI& ui) {
    workflow_.beginChange();
    refreshPrompt(ui);
}

void PinScreenController::cancelChange() {
    workflow_.cancelChange();
}

KiddosPin::WorkflowResult PinScreenController::submit(UI& ui) {
    const KiddosPin::WorkflowResult result = workflow_.submit();
    refreshPrompt(ui);
    return result;
}

bool PinScreenController::isChanging() const {
    return workflow_.isChanging();
}

void PinScreenController::adjustDigit(int delta) {
    workflow_.adjustDigit(delta);
}

void PinScreenController::setDigit(int value) {
    workflow_.setDigit(value);
}

void PinScreenController::moveCursor(int delta) {
    workflow_.moveCursor(delta);
}

const char* PinScreenController::digits() const {
    return workflow_.digits();
}

int PinScreenController::position() const {
    return workflow_.position();
}

bool PinScreenController::hasError() const {
    return workflow_.hasError();
}

} // namespace KiddosApp
