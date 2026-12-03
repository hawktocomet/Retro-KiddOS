// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerLauncher.hpp"

#include "../input/GamepadChordMonitor.hpp"

#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

constexpr const char* RetroArch = "/usr/bin/retroarch";
constexpr const char* Config =
    "/storage/.config/retroarch/retroarch.cfg";

std::string formatHexPort(std::uint16_t port) {
    char hex[5]{};
    std::snprintf(hex, sizeof(hex), "%04X", static_cast<unsigned int>(port));
    return hex;
}

bool waitForChildExit(pid_t child, int& status, bool& reaped,
                      std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!reaped) {
        pid_t result;
        do {
            result = waitpid(child, &status, WNOHANG);
        } while (result < 0 && errno == EINTR);

        if (result == child) {
            reaped = true;
            return true;
        }
        if (result < 0) {
            if (errno == ECHILD) reaped = true;
            return reaped;
        }
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return true;
}

void terminateChildProcess(pid_t child, int& status, bool& reaped) {
    if (reaped) return;

    if (kill(child, SIGINT) == 0 || errno == ESRCH) {
        if (waitForChildExit(child, status, reaped, std::chrono::seconds(2)))
            return;
    }

    if (kill(child, SIGTERM) == 0 || errno == ESRCH) {
        if (waitForChildExit(child, status, reaped, std::chrono::seconds(1)))
            return;
    }

    kill(child, SIGKILL);
    while (!reaped && waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) break;
    }
    reaped = true;
}

bool waitForHostNetplayListener(pid_t child, int& status, bool& reaped,
                                std::chrono::seconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (waitForChildExit(child, status, reaped, std::chrono::milliseconds(0)))
            return false;

        std::ifstream tcp4("/proc/net/tcp");
        if (tcp4 && hasListeningPortInProcNetTcp(tcp4, NetplayPort))
            return true;

        std::ifstream tcp6("/proc/net/tcp6");
        if (tcp6 && hasListeningPortInProcNetTcp(tcp6, NetplayPort))
            return true;

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return false;
}

} // namespace

std::string buildNetplayOverrideConfig() {
    return
        "libretro_info_path = \"/tmp/cores\"\n"
        "core_info_savestate_bypass = \"true\"\n"
        "run_ahead_enabled = \"false\"\n"
        "rewind_enable = \"false\"\n"
        "savestate_auto_load = \"false\"\n"
        // Each handheld uses its local Player 1 bindings; RetroArch maps the
        // client-side Player 1 controls to that session's assigned player.
        "netplay_client_swap_input = \"true\"\n"
        "netplay_use_mitm_server = \"false\"\n"
        "netplay_nat_traversal = \"false\"\n"
        "netplay_public_announce = \"false\"\n"
        "netplay_input_latency_frames_min = \"3\"\n"
        "netplay_check_frames = \"0\"\n";
}

bool writeNetplayOverrideFile(const std::string& path) {
    const std::string contents = buildNetplayOverrideConfig();
    std::string temporary = path + ".XXXXXX";
    std::vector<char> buffer(temporary.begin(), temporary.end());
    buffer.push_back('\0');

    const int fd = mkstemp(buffer.data());
    if (fd < 0) return false;

    std::size_t offset = 0;
    while (offset < contents.size()) {
        const ssize_t count = write(
            fd, contents.data() + offset, contents.size() - offset);
        if (count < 0) {
            if (errno == EINTR) continue;
            close(fd);
            unlink(buffer.data());
            return false;
        }
        offset += static_cast<std::size_t>(count);
    }

    if (fchmod(fd, 0600) != 0) {
        close(fd);
        unlink(buffer.data());
        return false;
    }
    close(fd);

    if (std::rename(buffer.data(), path.c_str()) != 0) {
        unlink(buffer.data());
        return false;
    }
    return true;
}

std::vector<std::string> buildLaunchArguments(
    const GameDefinition& game,
    bool host,
    const std::string& hostIp,
    const std::string& configPath) {
    std::vector<std::string> arguments = {
        RetroArch,
        "--verbose",
        "--libretro", game.corePath,
        "--config", Config,
        "--appendconfig", configPath
    };

    if (host) {
        arguments.push_back("--host");
    } else {
        arguments.push_back("--connect");
        arguments.push_back(hostIp);
    }

    arguments.push_back("--port");
    arguments.push_back(std::to_string(NetplayPort));
    arguments.push_back("--nick");
    arguments.push_back(host ? "Player 1" : "Player");
    arguments.push_back(game.romPath);
    return arguments;
}

bool hasListeningPortInProcNetTcp(
    std::istream& tcpStream, std::uint16_t port) {
    const std::string expectedHex = formatHexPort(port);
    std::string line;
    std::getline(tcpStream, line); // header
    while (std::getline(tcpStream, line)) {
        std::istringstream fields(line);
        std::string slot, local, remote, state;
        if (!(fields >> slot >> local >> remote >> state))
            continue;

        const auto colon = local.rfind(':');
        if (colon == std::string::npos)
            continue;

        std::string portHex = local.substr(colon + 1);
        for (char& ch : portHex)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        for (char& ch : state)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

        if (portHex == expectedHex && state == "0A")
            return true;
    }
    return false;
}

bool waitForTcpPortReady(
    const std::string& hostIp,
    std::uint16_t port,
    std::chrono::milliseconds timeout) {
    if (timeout.count() <= 0) return false;

    sockaddr_in target{};
    target.sin_family = AF_INET;
    target.sin_port = htons(port);
    if (inet_pton(AF_INET, hostIp.c_str(), &target.sin_addr) != 1)
        return false;

    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        const int fd = socket(
            AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        const int connectResult = connect(
            fd, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
        if (connectResult == 0) {
            close(fd);
            return true;
        }

        if (errno == EINPROGRESS) {
            const auto remaining = std::chrono::duration_cast<
                std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now());
            const int waitMs = static_cast<int>(
                std::min<long long>(250, std::max<long long>(1, remaining.count())));
            pollfd pfd{fd, POLLOUT, 0};
            int ready;
            do {
                ready = poll(&pfd, 1, waitMs);
            } while (ready < 0 && errno == EINTR);

            if (ready > 0 && (pfd.revents & POLLOUT)) {
                int socketError = 0;
                socklen_t errorLen = sizeof(socketError);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR,
                               &socketError, &errorLen) == 0 &&
                    socketError == 0) {
                    close(fd);
                    return true;
                }
            }
        }

        close(fd);
        if (std::chrono::steady_clock::now() >= deadline)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return false;
}

bool launchGame(const GameDefinition& game, bool host,
                const std::function<void()>& onHostReady,
                const std::string& hostIp) {
    if (access(RetroArch, X_OK) != 0 ||
        access(Config, R_OK) != 0 ||
        access(game.corePath.c_str(), R_OK) != 0 ||
        access(game.romPath.c_str(), R_OK) != 0) {
        std::fprintf(stderr,
            "KiddOS: multiplayer game, core, or RetroArch is unavailable\n");
        return false;
    }

    if (!writeNetplayOverrideFile(NetplayOverridePath)) {
        std::fprintf(stderr,
            "KiddOS: unable to create %s\n", NetplayOverridePath);
        return false;
    }

    if (!host &&
        !waitForTcpPortReady(hostIp, NetplayPort, std::chrono::seconds(15))) {
        std::fprintf(stderr,
            "KiddOS: host %s:%u was not ready in time\n",
            hostIp.c_str(), static_cast<unsigned int>(NetplayPort));
        unlink(NetplayOverridePath);
        return false;
    }

    const std::vector<std::string> arguments =
        buildLaunchArguments(game, host, hostIp, NetplayOverridePath);

    const pid_t child = fork();
    if (child < 0) {
        unlink(NetplayOverridePath);
        return false;
    }

    if (child == 0) {
        std::vector<char*> argv;
        argv.reserve(arguments.size() + 1);
        for (const auto& argument : arguments)
            argv.push_back(const_cast<char*>(argument.c_str()));
        argv.push_back(nullptr);
        execv(RetroArch, argv.data());
        _exit(127);
    }

    int status = 0;
    bool reaped = false;
    if (host) {
        if (!waitForHostNetplayListener(
                child, status, reaped, std::chrono::seconds(15))) {
            std::fprintf(stderr,
                "KiddOS: RetroArch did not open netplay port %u in time\n",
                static_cast<unsigned int>(NetplayPort));
            terminateChildProcess(child, status, reaped);
            unlink(NetplayOverridePath);
            return false;
        }
        if (onHostReady) onHostReady();
    }

    // Keep the established Start+Select double-chord available while
    // RetroArch is running. The application UI is suspended during launchGame,
    // so the monitor must live in this wait loop.
    KiddosInput::GamepadChordMonitor chordMonitor;
    bool requestedExit = false;
    bool sentGracefulSignal = false;
    bool sentTermSignal = false;
    std::chrono::steady_clock::time_point escalateAt{};
    while (!reaped) {
        const pid_t result = waitpid(child, &status, WNOHANG);
        if (result == child) {
            reaped = true;
            break;
        }
        if (result < 0) {
            if (errno == EINTR) continue;
            unlink(NetplayOverridePath);
            return false;
        }

        const auto now = std::chrono::steady_clock::now();
        if (!requestedExit && chordMonitor.pollDoubleChord(true)) {
            requestedExit = true;
            sentGracefulSignal = true;
            escalateAt = now + std::chrono::seconds(2);
            kill(child, SIGINT);
        } else if (requestedExit && sentGracefulSignal && !sentTermSignal &&
                   now >= escalateAt) {
            sentTermSignal = true;
            escalateAt = now + std::chrono::seconds(1);
            kill(child, SIGTERM);
        } else if (requestedExit && sentTermSignal && now >= escalateAt) {
            // Do not leave the child trapped in the foreground if it ignores
            // graceful shutdown signals.
            kill(child, SIGKILL);
            escalateAt = std::chrono::steady_clock::time_point::max();
        }
        usleep(16000);
    }

    unlink(NetplayOverridePath);
    return requestedExit ||
           (WIFEXITED(status) && WEXITSTATUS(status) == 0);
}

} // namespace KiddosMultiplayer
