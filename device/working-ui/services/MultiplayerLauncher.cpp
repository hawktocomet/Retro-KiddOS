// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerLauncher.hpp"

#include "../input/GamepadChordMonitor.hpp"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <cstdlib>
#include <sys/stat.h>
#include <string>
#include <sstream>
#include <thread>
#include <sys/types.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

constexpr const char* RetroArch = "/usr/bin/retroarch";
constexpr const char* Config =
    "/storage/.config/retroarch/retroarch.cfg";
constexpr unsigned int NetplayPort = 55435;

bool writeNetplayOverride(std::string& path) {
    char temporary[] = "/tmp/kiddos-netplay-bypass-XXXXXX";
    const int fd = mkstemp(temporary);
    if (fd < 0) return false;

    constexpr char contents[] =
        "libretro_info_path = \"/tmp/cores\"\\n"
        "core_info_savestate_bypass = \"true\"\\n"
        "netplay_use_mitm_server = \"false\"\\n"
        "netplay_nat_traversal = \"false\"\\n"
        "run_ahead_enabled = \"false\"\\n"
        "rewind_enable = \"false\"\\n"
        "savestate_auto_load = \"false\"\\n"
        "netplay_input_latency_frames_min = \"3\"\\n";
    std::size_t offset = 0;
    while (offset < sizeof(contents) - 1) {
        const ssize_t count = write(
            fd, contents + offset, sizeof(contents) - 1 - offset);
        if (count < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(temporary);
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }

    if (fchmod(fd, 0600) != 0) {
        close(fd);
        unlink(temporary);
        return false;
    }
    close(fd);
    path = temporary;
    return true;
}

bool waitForHostNetplayListener(std::chrono::seconds timeout) {
    constexpr char PortHex[] = "D88B"; // TCP 55435
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        std::ifstream tcp("/proc/net/tcp");
        std::string line;
        std::getline(tcp, line); // header
        while (std::getline(tcp, line)) {
            std::istringstream fields(line);
            std::string slot, local, remote, state;
            if (fields >> slot >> local >> remote >> state) {
                const auto colon = local.rfind(':');
                if (colon != std::string::npos &&
                    local.substr(colon + 1) == PortHex && state == "0A")
                    return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

} // namespace

bool launchGame(const GameDefinition& game, bool host,
                const std::function<void()>& onHostReady) {
    if (access(RetroArch, X_OK) != 0 ||
        access(Config, R_OK) != 0 ||
        access(game.corePath.c_str(), R_OK) != 0 ||
        access(game.romPath.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: multiplayer game, core, or RetroArch is unavailable\n");
        return false;
    }

    std::string bypassPath;
    if (!writeNetplayOverride(bypassPath)) {
        std::fprintf(stderr,
            "KiddOS: unable to create the known-good netplay override\n");
        return false;
    }

    std::vector<std::string> arguments = {
        RetroArch,
        "--verbose",
        "--libretro", game.corePath,
        "--config", Config
    };

    // Both sides must use the same eligibility/core-info override as the
    // verified manual Sailor Moon session.
    arguments.push_back("--appendconfig");
    arguments.push_back(bypassPath);
    if (host) {
        arguments.push_back("--host");
    } else {
        arguments.push_back("--connect");
        arguments.push_back("10.0.0.1");
    }

    arguments.push_back("--port");
    arguments.push_back(std::to_string(NetplayPort));
    arguments.push_back("--nick");
    arguments.push_back("Player");
    arguments.push_back(game.romPath);

    const pid_t child = fork();
    if (child < 0) {
        if (!bypassPath.empty()) unlink(bypassPath.c_str());
        return false;
    }

    if (child == 0) {
        std::vector<char*> argv;
        argv.reserve(arguments.size() + 1);
        for (auto& argument : arguments)
            argv.push_back(const_cast<char*>(argument.c_str()));
        argv.push_back(nullptr);
        execv(RetroArch, argv.data());
        _exit(127);
    }

    if (host) {
        if (!waitForHostNetplayListener(std::chrono::seconds(15))) {
            std::fprintf(stderr,
                "KiddOS: RetroArch did not open netplay port %u in time\\n",
                NetplayPort);
            kill(child, SIGTERM);
            const auto deadline = std::chrono::steady_clock::now() +
                                  std::chrono::seconds(2);
            while (std::chrono::steady_clock::now() < deadline) {
                const pid_t result = waitpid(child, &status, WNOHANG);
                if (result == child) {
                    unlink(bypassPath.c_str());
                    return false;
                }
                usleep(20000);
            }
            kill(child, SIGKILL);
            while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            unlink(bypassPath.c_str());
            return false;
        }
        if (onHostReady) onHostReady();
    }

    // Keep the established Start+Select double-chord available while
    // RetroArch is running. The application UI is suspended during launchGame,
    // so the monitor must live in this wait loop.
    KiddosInput::GamepadChordMonitor chordMonitor;
    int status = 0;
    bool requestedExit = false;
    std::chrono::steady_clock::time_point forceExitAt{};
    for (;;) {
        const pid_t result = waitpid(child, &status, WNOHANG);
        if (result == child) break;
        if (result < 0) {
            if (errno == EINTR) continue;
            if (!bypassPath.empty()) unlink(bypassPath.c_str());
            return false;
        }

        if (!requestedExit && chordMonitor.pollDoubleChord(true)) {
            requestedExit = true;
            forceExitAt = std::chrono::steady_clock::now() +
                          std::chrono::seconds(2);
            kill(child, SIGTERM);
        } else if (requestedExit &&
                   std::chrono::steady_clock::now() >= forceExitAt) {
            // Do not leave the child trapped in the foreground if it ignores
            // the graceful exit signal.
            kill(child, SIGKILL);
            forceExitAt = std::chrono::steady_clock::time_point::max();
        }
        usleep(16000);
    }

    if (!bypassPath.empty()) unlink(bypassPath.c_str());
    return requestedExit ||
           (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

} // namespace KiddosMultiplayer
