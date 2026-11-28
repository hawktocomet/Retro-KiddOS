// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/PinScreenController.hpp"
#include "../ui/UI.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
std::vector<std::string> madeText;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}
} // namespace

// SDL text-resource stubs: this test exercises controller coordination,
// not SDL rendering.
Text makeText(SDL_Renderer*, TTF_Font*, const char* value, SDL_Color) {
    madeText.emplace_back(value ? value : "");
    return {};
}

void destroyText(Text& text) {
    text = {};
}

int main() {
    KiddosPin::PinWorkflow workflow("/tmp/kiddos-pin-screen-controller-test");
    KiddosApp::PinScreenController controller(workflow);
    UI ui{};

    controller.beginUnlock(ui);
    check(madeText.size() == 2, "beginUnlock refreshes both prompt resources");
    check(madeText[0] == "ENTER PARENT PIN",
          "unlock prompt is displayed");
    check(madeText[1] == "INCORRECT PIN - TRY AGAIN",
          "unlock feedback is displayed");
    check(!controller.isChanging(), "unlock is not a PIN-change workflow");

    controller.setDigit(4);
    check(std::string(controller.digits()) == "4000",
          "digit entry is forwarded to PinWorkflow");
    check(controller.position() == 1,
          "digit entry advances the cursor");

    controller.moveCursor(-1);
    check(controller.position() == 0,
          "cursor movement is forwarded to PinWorkflow");
    controller.adjustDigit(1);
    check(std::string(controller.digits()) == "5000",
          "digit adjustment is forwarded to PinWorkflow");

    controller.beginChange(ui);
    check(controller.isChanging(), "beginChange enters PIN-change workflow");
    check(madeText[madeText.size() - 2] == "ENTER CURRENT PIN",
          "change prompt is displayed");

    controller.cancelChange();
    check(!controller.isChanging(), "cancelChange returns to unlock workflow");
    check(std::string(controller.digits()) == "0000",
          "cancelChange resets entered digits");

    std::cout << "PASS: PinScreenController coordination tests\n";
    return 0;
}
