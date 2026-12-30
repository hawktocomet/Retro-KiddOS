// SPDX-License-Identifier: GPL-3.0-or-later
#include "../services/GameControlOverlayRuntime.hpp"

#include <iostream>
#include <string>

int main() {
    using KiddosGames::GameControlOverlayRuntime::kSystemHookPath;
    using KiddosGames::GameControlOverlayRuntime::ldPreloadValue;

    if (std::string(kSystemHookPath) !=
        "/usr/lib/kiddos/libkiddos-system-overlay.so") {
        std::cerr << "game overlay did not resolve from immutable SYSTEM\n";
        return 1;
    }
    if (ldPreloadValue(nullptr) != kSystemHookPath) {
        std::cerr << "LD_PRELOAD did not include the SYSTEM hook\n";
        return 1;
    }
    if (ldPreloadValue("/usr/lib/other-hook.so") !=
        std::string(kSystemHookPath) + " /usr/lib/other-hook.so") {
        std::cerr << "LD_PRELOAD did not preserve the inherited hook\n";
        return 1;
    }
    if (ldPreloadValue(kSystemHookPath) != kSystemHookPath) {
        std::cerr << "LD_PRELOAD duplicated the SYSTEM overlay hook\n";
        return 1;
    }
    std::cout << "PASS: game overlay resolves and injects from SYSTEM\n";
    return 0;
}
