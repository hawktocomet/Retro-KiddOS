// SPDX-License-Identifier: GPL-3.0-or-later
#include "../services/GameControlCardSession.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace {

bool mapped(const std::string& path) {
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line))
        if (line.find(path) != std::string::npos) return true;
    return false;
}

int childCheck(int argc, char** argv) {
    if (argc != 5) return 20;
    const std::string hook = argv[2];
    const std::string inherited = argv[3];
    const char* ipc = std::getenv("KIDDOS_CONTROL_CARD");
    const char* preload = std::getenv("LD_PRELOAD");
    if (!ipc || std::string(ipc) != argv[4]) return 21;
    if (!KiddosGames::GameControlOverlayRuntime::containsPreloadPath(
            preload, hook.c_str()) ||
        !KiddosGames::GameControlOverlayRuntime::containsPreloadPath(
            preload, inherited.c_str())) return 22;
    if (!mapped(hook) || !mapped(inherited)) return 23;
    std::ifstream card(ipc, std::ios::binary);
    const std::string pixels((std::istreambuf_iterator<char>(card)),
                             std::istreambuf_iterator<char>());
    if (pixels.size() != 208U * 54U * 4U ||
        pixels.compare(0, 12, "KIDDOS_THEME") != 0) return 24;
    if (std::getenv("KIDDOS_TEST_GAME_OVERLAY")) return 25;
    std::cout << "PASS: production exec helper mapped both preload test objects, "
                 "retained the inherited preload, and received themed IPC data\n";
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--child")
        return childCheck(argc, argv);
    if (argc != 4) {
        std::cerr << "usage: test overlay.so inherited.so temp-directory-template\n";
        return 2;
    }
    if (std::string(KiddosGames::GameControlOverlayRuntime::kSystemHookPath) !=
        "/usr/lib/kiddos/libkiddos-system-overlay.so") {
        std::cerr << "production overlay path changed unexpectedly\n";
        return 1;
    }

    const std::string hook = argv[1];
    const std::string inherited = argv[2];
    const std::string directoryTemplate = std::string(argv[3]) +
        "/ipc-XXXXXX";
    const auto status = KiddosGames::GameControlOverlayRuntime::activationStatus(
        hook.c_str());
    if (!status.enabled) {
        std::cerr << "production default-on activation unexpectedly skipped: "
                  << status.reason << '\n';
        return 1;
    }

    KiddosGames::GameControlCardSession session(
        hook.c_str(), directoryTemplate.c_str());
    if (!session.enabled()) return 1;
    std::string pixels(208U * 54U * 4U, '\0');
    pixels.replace(0, 12, "KIDDOS_THEME");
    if (!session.publishPixels(pixels)) {
        std::cerr << "could not publish test theme card\n";
        return 1;
    }

    const pid_t child = fork();
    if (child < 0) {
        std::cerr << "fork failed: " << std::strerror(errno) << '\n';
        return 1;
    }
    if (child == 0) {
        if (setenv("LD_PRELOAD", inherited.c_str(), 1) != 0) _exit(30);
        char* childArgs[] = {
            argv[0], const_cast<char*>("--child"),
            const_cast<char*>(hook.c_str()), const_cast<char*>(inherited.c_str()),
            const_cast<char*>(session.path()), nullptr,
        };
        KiddosGames::execWithGameControlOverlay(session, argv[0], childArgs);
        _exit(31);
    }

    int waitStatus = 0;
    while (waitpid(child, &waitStatus, 0) < 0) {
        if (errno == EINTR) continue;
        std::cerr << "waitpid failed: " << std::strerror(errno) << '\n';
        return 1;
    }
    if (!WIFEXITED(waitStatus) || WEXITSTATUS(waitStatus) != 0) {
        std::cerr << "process-level overlay injection check failed, status="
                  << waitStatus << '\n';
        return 1;
    }

    std::cout << "PASS: no opt-in or disable marker or experimental build flag is required\n";
    return 0;
}
