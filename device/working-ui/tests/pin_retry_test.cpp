// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../security/PinWorkflow.hpp"
#include "../security/pin_store.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>

int main() {
    char path[] = "/tmp/kiddos-pin-retry-XXXXXX";
    char* directory = mkdtemp(path);
    if (!directory || !KiddosPin::initializePinStore(directory)) return 1;

    KiddosPin::PinWorkflow workflow(directory, std::chrono::milliseconds(30));
    for (int attempt = 0; attempt < 4; ++attempt) {
        workflow.beginUnlock();
        workflow.setDigit(0); workflow.setDigit(0);
        workflow.setDigit(0); workflow.setDigit(0);
        if (workflow.submit() != KiddosPin::WorkflowResult::Pending ||
            !workflow.hasError()) return 2;
    }

    workflow.beginUnlock();
    workflow.setDigit(0); workflow.setDigit(0);
    workflow.setDigit(0); workflow.setDigit(0);
    if (workflow.submit() != KiddosPin::WorkflowResult::Pending ||
        !workflow.hasError() ||
        std::string(workflow.feedback()).find("TOO MANY") == std::string::npos)
        return 3;

    workflow.beginUnlock();
    workflow.setDigit(1); workflow.setDigit(2);
    workflow.setDigit(3); workflow.setDigit(4);
    if (workflow.submit() != KiddosPin::WorkflowResult::Pending) return 4;

    std::this_thread::sleep_for(std::chrono::milliseconds(40));
    workflow.beginUnlock();
    workflow.setDigit(1); workflow.setDigit(2);
    workflow.setDigit(3); workflow.setDigit(4);
    if (workflow.submit() != KiddosPin::WorkflowResult::Unlocked) return 5;

    std::filesystem::remove_all(directory);
    std::cout << "PASS: PIN retry delay applies after five failures and expires\n";
    return 0;
}
