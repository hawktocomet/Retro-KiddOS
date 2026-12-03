// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerWifiOwnership.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <utility>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

struct CommandResult {
    int exitCode = -1;
    bool timedOut = false;
    std::string output;
};

CommandResult runCommand(const std::vector<std::string>& arguments,
                         int timeoutSeconds) {
    CommandResult result;
    if (arguments.empty() || timeoutSeconds <= 0) return result;

    int pipeFd[2] = {-1, -1};
    if (pipe(pipeFd) != 0) return result;

    const pid_t child = fork();
    if (child < 0) {
        close(pipeFd[0]);
        close(pipeFd[1]);
        return result;
    }

    if (child == 0) {
        close(pipeFd[0]);
        if (dup2(pipeFd[1], STDOUT_FILENO) < 0 ||
            dup2(pipeFd[1], STDERR_FILENO) < 0)
            _exit(127);
        close(pipeFd[1]);
        const int nullFd = open("/dev/null", O_RDONLY);
        if (nullFd >= 0) {
            dup2(nullFd, STDIN_FILENO);
            if (nullFd != STDIN_FILENO) close(nullFd);
        }

        std::vector<char*> argv;
        argv.reserve(arguments.size() + 1);
        for (const auto& argument : arguments)
            argv.push_back(const_cast<char*>(argument.c_str()));
        argv.push_back(nullptr);
        execv(argv[0], argv.data());
        _exit(127);
    }

    close(pipeFd[1]);
    const int flags = fcntl(pipeFd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pipeFd[0], F_SETFL, flags | O_NONBLOCK);

    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::seconds(timeoutSeconds);
    bool childExited = false;
    int status = 0;
    char buffer[1024];

    while (!childExited || std::chrono::steady_clock::now() < deadline) {
        for (;;) {
            const ssize_t count = read(pipeFd[0], buffer, sizeof(buffer));
            if (count > 0) {
                result.output.append(buffer, static_cast<std::size_t>(count));
                if (result.output.size() > 8192)
                    result.output.erase(0, result.output.size() - 8192);
                continue;
            }
            if (count < 0 && errno == EINTR) continue;
            break;
        }

        if (!childExited) {
            const pid_t waited = waitpid(child, &status, WNOHANG);
            if (waited == child || (waited < 0 && errno == ECHILD))
                childExited = true;
            else if (waited < 0 && errno != EINTR)
                break;
        }

        if (childExited) {
            // Drain any final output and do not wait for the whole deadline.
            for (;;) {
                const ssize_t count = read(pipeFd[0], buffer, sizeof(buffer));
                if (count > 0) {
                    result.output.append(buffer,
                                         static_cast<std::size_t>(count));
                    continue;
                }
                if (count < 0 && errno == EINTR) continue;
                break;
            }
            break;
        }

        if (std::chrono::steady_clock::now() >= deadline) {
            result.timedOut = true;
            kill(child, SIGTERM);
            const auto stopDeadline = std::chrono::steady_clock::now() +
                std::chrono::milliseconds(500);
            while (std::chrono::steady_clock::now() < stopDeadline) {
                if (waitpid(child, &status, WNOHANG) == child) {
                    childExited = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            if (!childExited) {
                kill(child, SIGKILL);
                while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            }
            break;
        }

        pollfd pending{pipeFd[0], POLLIN, 0};
        int ready;
        do {
            ready = poll(&pending, 1, 50);
        } while (ready < 0 && errno == EINTR);
    }

    close(pipeFd[0]);
    if (childExited && WIFEXITED(status)) result.exitCode = WEXITSTATUS(status);
    return result;
}

std::string trim(const std::string& value) {
    const std::size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool parseBoolProperty(const std::string& output,
                       const std::string& property,
                       bool& value) {
    std::istringstream lines(output);
    std::string line;
    const std::string prefix = property + " = ";
    while (std::getline(lines, line)) {
        line = trim(line);
        if (line.rfind(prefix, 0) != 0) continue;
        const std::string text = trim(line.substr(prefix.size()));
        if (text == "True") {
            value = true;
            return true;
        }
        if (text == "False") {
            value = false;
            return true;
        }
        return false;
    }
    return false;
}

std::string parseServiceId(const std::string& line) {
    std::istringstream fields(line);
    std::string token;
    std::string last;
    while (fields >> token) last = token;
    if (last.rfind("wifi_", 0) != 0) return {};
    if (!std::all_of(last.begin(), last.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') ||
                   (ch >= 'A' && ch <= 'Z') ||
                   (ch >= '0' && ch <= '9') || ch == '_';
        }))
        return {};
    return last;
}

bool stateIsConnected(const std::string& output) {
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        if (line.rfind("State = ", 0) == 0) {
            const std::string value = line.substr(8);
            return value == "ready" || value == "online";
        }
    }
    return false;
}

class ConnmanWifiOwnershipBackend final : public WifiOwnershipBackend {
public:
    bool inspect(WifiState& state) override {
        state = {};
        const CommandResult technology = runCommand(
            {"/usr/bin/connmanctl", "technologies"}, 5);
        const CommandResult services = runCommand(
            {"/usr/bin/connmanctl", "services"}, 5);
        if (technology.exitCode != 0 || services.exitCode != 0)
            return false;

        bool inWifiSection = false;
        bool powerFound = false;
        std::istringstream technologyLines(technology.output);
        std::string line;
        while (std::getline(technologyLines, line)) {
            const std::string clean = trim(line);
            if (clean.rfind("/net/connman/technology/", 0) == 0)
                inWifiSection = clean == "/net/connman/technology/wifi";
            if (inWifiSection &&
                parseBoolProperty(clean, "Powered", state.powered))
                powerFound = true;
            if (inWifiSection &&
                parseBoolProperty(clean, "Connected", state.connected))
                continue;
        }
        if (!powerFound) return false;

        std::vector<std::string> serviceIds;
        std::istringstream serviceLines(services.output);
        while (std::getline(serviceLines, line)) {
            const std::string serviceId = parseServiceId(line);
            if (serviceId.empty() ||
                std::find(serviceIds.begin(), serviceIds.end(), serviceId) !=
                    serviceIds.end())
                continue;
            serviceIds.push_back(serviceId);
        }

        for (const auto& serviceId : serviceIds) {
            const CommandResult properties = runCommand(
                {"/usr/bin/connmanctl", "services", "--properties",
                 serviceId}, 5);
            if (properties.exitCode != 0) return false;

            WifiProfileState profile;
            profile.serviceId = serviceId;
            if (!parseBoolProperty(properties.output, "AutoConnect",
                                   profile.autoConnect))
                return false;
            profile.connected = stateIsConnected(properties.output);
            if (profile.connected) {
                state.connected = true;
            }
            if (profile.connected && state.connectedServiceId.empty())
                state.connectedServiceId = serviceId;
            state.profiles.push_back(std::move(profile));
        }

        const CommandResult powerSave = runCommand(
            {"/usr/sbin/iw", "dev", "wlan0", "get", "power_save"}, 5);
        if (powerSave.exitCode != 0) return false;
        state.powerSaveKnown = true;
        if (powerSave.output.find("Power save: on") != std::string::npos) {
            state.powerSaveOn = true;
        } else if (powerSave.output.find("Power save: off") ==
                   std::string::npos) {
            return false;
        }

        return !state.connected || !state.connectedServiceId.empty();
    }

    bool setPowered(bool powered) override {
        const CommandResult result = runCommand(
            {"/usr/bin/connmanctl", powered ? "enable" : "disable", "wifi"},
            8);
        return result.exitCode == 0;
    }

    bool setPowerSave(bool enabled) override {
        const CommandResult result = runCommand(
            {"/usr/sbin/iw", "dev", "wlan0", "set", "power_save",
             enabled ? "on" : "off"}, 5);
        return result.exitCode == 0;
    }

    bool setAutoConnect(const std::string& serviceId,
                        bool enabled) override {
        const CommandResult result = runCommand(
            {"/usr/bin/connmanctl", "config", serviceId,
             "--autoconnect", enabled ? "yes" : "no"}, 8);
        return result.exitCode == 0;
    }

    bool disconnect(const std::string& serviceId) override {
        const CommandResult result = runCommand(
            {"/usr/bin/connmanctl", "disconnect", serviceId}, 8);
        return result.exitCode == 0;
    }

    bool restoreSavedProfile(const std::string& serviceId,
                             int timeoutSeconds) override {
        if (serviceId.empty() || timeoutSeconds <= 0) return false;
        const CommandResult result = runCommand(
            {"/usr/bin/python3", "/storage/roms/.kiddos/wifi_helper.py",
             "connect", "/net/connman/service/" + serviceId},
            timeoutSeconds);
        return result.exitCode == 0 &&
               result.output.find("CONNECTED") != std::string::npos;
    }
};

} // namespace

MultiplayerWifiOwnership::MultiplayerWifiOwnership(
    WifiOwnershipBackend& backend) : backend_(backend) {}

MultiplayerWifiOwnership::~MultiplayerWifiOwnership() {
    if (!release())
        std::fprintf(stderr,
            "KiddOS: normal Wi-Fi restoration did not complete cleanly\n");
}

bool MultiplayerWifiOwnership::acquire() {
    if (acquired_) return true;

    WifiState state;
    if (!backend_.inspect(state)) return false;
    originalPower_ = state.powered;
    originalPowerSaveOn_ = state.powerSaveOn;
    originalProfiles_ = state.profiles;
    originalConnectedServiceId_ = state.connectedServiceId;
    snapshotReady_ = true;

    for (const auto& profile : originalProfiles_) {
        if (!profile.autoConnect) continue;
        if (!backend_.setAutoConnect(profile.serviceId, false)) {
            rollback();
            return false;
        }
    }

    if (!state.powered && !backend_.setPowered(true)) {
        rollback();
        return false;
    }

    if (state.connected) {
        if (state.connectedServiceId.empty() ||
            !backend_.disconnect(state.connectedServiceId)) {
            rollback();
            return false;
        }

        const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::seconds(12);
        bool disconnected = false;
        while (std::chrono::steady_clock::now() < deadline) {
            WifiState current;
            if (!backend_.inspect(current)) break;
            if (!current.connected) {
                disconnected = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        if (!disconnected) {
            rollback();
            return false;
        }
    }

    WifiState ready;
    if (!backend_.inspect(ready) || !ready.powered || ready.connected) {
        rollback();
        return false;
    }
    if (!ready.powerSaveKnown || !backend_.setPowerSave(false)) {
        rollback();
        return false;
    }
    acquired_ = true;
    return true;
}

bool MultiplayerWifiOwnership::rollback() {
    acquired_ = true;
    return release();
}

bool MultiplayerWifiOwnership::release() {
    if (!snapshotReady_) return true;

    bool restored = true;
    if (!originalConnectedServiceId_.empty() && originalPower_) {
        restored = backend_.restoreSavedProfile(
            originalConnectedServiceId_, 120) && restored;
    }

    for (const auto& profile : originalProfiles_) {
        if (profile.autoConnect &&
            !backend_.setAutoConnect(profile.serviceId, true))
            restored = false;
    }

    // The validated helper intentionally leaves power save off after a home
    // Wi-Fi reconnection. When there was no active home profile, restore the
    // pre-session setting exactly.
    if (originalConnectedServiceId_.empty() &&
        !backend_.setPowerSave(originalPowerSaveOn_))
        restored = false;

    if (!originalPower_ && !backend_.setPowered(false)) restored = false;

    snapshotReady_ = false;
    acquired_ = false;
    originalProfiles_.clear();
    originalConnectedServiceId_.clear();
    return restored;
}

WifiOwnershipBackend& systemWifiOwnershipBackend() {
    static ConnmanWifiOwnershipBackend backend;
    return backend;
}

} // namespace KiddosMultiplayer
