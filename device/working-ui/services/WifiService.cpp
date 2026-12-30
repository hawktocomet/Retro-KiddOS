// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "WifiService.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <fcntl.h>
#include <initializer_list>
#include <signal.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <poll.h>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include <sys/file.h>
#include <sys/stat.h>
#include <syslog.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace KiddosServices {

namespace {

std::string safeDiagnosticText(const std::string& message) {
    std::string result;
    result.reserve(std::min<std::size_t>(message.size(), 480));
    for (const unsigned char character : message) {
        if (result.size() >= 480) break;
        result.push_back(character < 0x20 || character == 0x7f
            ? ' ' : static_cast<char>(character));
    }
    return result;
}

std::string currentBootId() {
    std::ifstream input("/proc/sys/kernel/random/boot_id");
    std::string value;
    if (!(input >> value)) return "unavailable";
    return value;
}

void appendPersistentWifiEvent(const std::string& message) {
    const char* configuredDirectory =
        std::getenv("KIDDOS_WIFI_DIAGNOSTICS_DIR");
    const std::string directory = configuredDirectory && *configuredDirectory
        ? configuredDirectory : "/storage/.kiddos-diagnostics";
    if (mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST) return;

    const int directoryFd = open(directory.c_str(),
        O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (directoryFd < 0) return;
    (void)fchmod(directoryFd, 0700);
    const int lockFd = openat(directoryFd, ".wifi-control.lock",
        O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lockFd < 0) {
        close(directoryFd);
        return;
    }
    if (flock(lockFd, LOCK_EX) != 0) {
        close(lockFd);
        close(directoryFd);
        return;
    }

    int logFd = openat(directoryFd, "wifi-control.log",
        O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (logFd >= 0) {
        (void)fchmod(logFd, 0600);
        struct stat info{};
        if (fstat(logFd, &info) == 0 && info.st_size >= 64 * 1024) {
            close(logFd);
            (void)unlinkat(directoryFd, "wifi-control.log.1", 0);
            if (renameat(directoryFd, "wifi-control.log", directoryFd,
                         "wifi-control.log.1") == 0) {
                (void)fsync(directoryFd);
            }
            logFd = openat(directoryFd, "wifi-control.log",
                O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (logFd >= 0) (void)fchmod(logFd, 0600);
        }
    }

    if (logFd >= 0) {
        timespec monotonic{};
        (void)clock_gettime(CLOCK_MONOTONIC, &monotonic);
        const auto monotonicMs =
            static_cast<long long>(monotonic.tv_sec) * 1000LL +
            monotonic.tv_nsec / 1000000LL;
        const std::time_t now = std::time(nullptr);
        std::tm utc{};
        (void)gmtime_r(&now, &utc);
        char timestamp[32]{};
        (void)std::strftime(timestamp, sizeof(timestamp),
                            "%Y-%m-%dT%H:%M:%SZ", &utc);
        const std::string line = std::string(timestamp) +
            " mono_ms=" + std::to_string(monotonicMs) +
            " boot=" + currentBootId() + " " + message + "\n";
        const char* cursor = line.data();
        std::size_t remaining = line.size();
        while (remaining > 0) {
            const ssize_t written = write(logFd, cursor, remaining);
            if (written > 0) {
                cursor += written;
                remaining -= static_cast<std::size_t>(written);
                continue;
            }
            if (written < 0 && errno == EINTR) continue;
            break;
        }
        (void)fsync(logFd);
        close(logFd);
    }
    (void)flock(lockFd, LOCK_UN);
    close(lockFd);
    close(directoryFd);
}

std::string childExitDescription(int status) {
    if (WIFEXITED(status))
        return "exit=" + std::to_string(WEXITSTATUS(status));
    if (WIFSIGNALED(status))
        return "signal=" + std::to_string(WTERMSIG(status));
    return "status=unavailable";
}

bool startSystemdUnitsAsync(const char* systemctl,
                            std::initializer_list<const char*> units,
                            pid_t& child) {
    std::vector<char*> arguments;
    arguments.reserve(units.size() + 3);
    arguments.push_back(const_cast<char*>(systemctl));
    arguments.push_back(const_cast<char*>("--quiet"));
    arguments.push_back(const_cast<char*>("start"));
    for (const auto* unit : units)
        arguments.push_back(const_cast<char*>(unit));
    arguments.push_back(nullptr);

    child = fork();
    if (child < 0) return false;
    if (child == 0) {
        (void)setpgid(0, 0);
        execv(systemctl, arguments.data());
        _exit(127);
    }
    (void)setpgid(child, child);
    return true;
}

void resetOperation(WifiOperation& operation) {
    operation.pid = -1;
    operation.startsNetworkServices = false;
    operation.stage = 0;
    operation.executable.clear();
}

void stopOperation(WifiOperation& operation) {
    if (operation.pid <= 0) return;
    // Startup commands may have spawned systemctl children. Kill the process
    // group so a timed out or abandoned request cannot keep running unseen.
    (void)kill(-operation.pid, SIGKILL);
    (void)kill(operation.pid, SIGKILL);
    int status = 0;
    while (waitpid(operation.pid, &status, 0) < 0 && errno == EINTR) {}
    operation.pid = -1;
}

} // namespace

void recordWifiDiagnostic(const std::string& message) {
    const std::string safe = safeDiagnosticText(message);
    if (safe.empty()) return;
    openlog("kiddos-ui", LOG_PID, LOG_USER);
    syslog(LOG_NOTICE, "wifi-control %s", safe.c_str());
    appendPersistentWifiEvent(safe);
}

bool startWifiServicesAsync(WifiOperation& operation,
                            std::chrono::seconds timeout) {
    if (operation.pid > 0) {
        recordWifiDiagnostic("service-start rejected reason=operation-busy");
        return false;
    }
    const char* systemctl = std::getenv("KIDDOS_WIFI_SYSTEMCTL");
    if (!systemctl || !*systemctl) systemctl = "/usr/bin/systemctl";
    operation.executable = systemctl;
    operation.startsNetworkServices = true;
    operation.stage = 0;
    operation.deadline = std::chrono::steady_clock::now() + timeout;
    recordWifiDiagnostic(std::string("service-start request stage=firewall") +
                         " executable=" + systemctl +
                         " unit=iptables.service");
    if (!startSystemdUnitsAsync(systemctl, {"iptables.service"},
                                operation.pid)) {
        recordWifiDiagnostic(std::string("service-start spawn-failed stage=firewall errno=") +
                             std::to_string(errno));
        resetOperation(operation);
        return false;
    }
    recordWifiDiagnostic("service-start spawned stage=firewall pid=" +
                         std::to_string(operation.pid));
    return true;
}

bool setWifiPowerAsync(bool enabled, WifiOperation& operation,
                       std::chrono::seconds timeout) {
    if (operation.pid > 0) {
        recordWifiDiagnostic("radio-command rejected reason=operation-busy");
        return false;
    }
    const char* command = std::getenv("KIDDOS_WIFI_CONNMANCTL");
    if (!command || !*command) command = "/usr/bin/connmanctl";
    operation.executable = command;
    operation.startsNetworkServices = false;
    operation.stage = 0;
    recordWifiDiagnostic(std::string("radio-command request command=") +
        command + (enabled ? " enable wifi" : " disable wifi"));
    const pid_t pid = fork();
    if (pid < 0) {
        recordWifiDiagnostic("radio-command spawn-failed errno=" +
                             std::to_string(errno));
        return false;
    }
    if (pid == 0) {
        (void)setpgid(0, 0);
        execl(command, command, enabled ? "enable" : "disable", "wifi",
              static_cast<char*>(nullptr));
        _exit(127);
    }
    (void)setpgid(pid, pid);
    operation.pid = pid;
    operation.deadline = std::chrono::steady_clock::now() + timeout;
    recordWifiDiagnostic("radio-command spawned pid=" + std::to_string(pid));
    return true;
}

WifiOperationResult pollWifiOperation(WifiOperation& operation) {
    if (operation.pid <= 0) return WifiOperationResult::Idle;
    int status = 0;
    pid_t result = waitpid(operation.pid, &status, WNOHANG);
    if (result == operation.pid) {
        const bool isServiceStart = operation.startsNetworkServices;
        const int completedStage = operation.stage;
        const std::string command = operation.executable;
        recordWifiDiagnostic(std::string(isServiceStart ? "systemd-start" :
                                         "radio-command") +
            " child-exit stage=" + std::to_string(completedStage) + " " +
            childExitDescription(status));
        operation.pid = -1;
        const bool succeeded = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (!succeeded) {
            resetOperation(operation);
            return WifiOperationResult::Failed;
        }
        if (isServiceStart && completedStage == 0) {
            if (std::chrono::steady_clock::now() >= operation.deadline) {
                recordWifiDiagnostic("service-start failed stage=network reason=deadline");
                resetOperation(operation);
                return WifiOperationResult::Failed;
            }
            recordWifiDiagnostic(
                "service-start request stage=network "
                "units=dbus.service,network-base.service,connman.service,"
                "kiddos-wifi-policy.service,rpp-wireless-health.timer,"
                "kiddos-identity.service,sshd.service");
            if (!startSystemdUnitsAsync(command.c_str(), {
                    "dbus.service", "network-base.service", "connman.service",
                    "kiddos-wifi-policy.service", "rpp-wireless-health.timer",
                    "kiddos-identity.service", "sshd.service",
                }, operation.pid)) {
                recordWifiDiagnostic("service-start spawn-failed stage=network errno=" +
                                     std::to_string(errno));
                resetOperation(operation);
                return WifiOperationResult::Failed;
            }
            operation.stage = 1;
            recordWifiDiagnostic("service-start spawned stage=network pid=" +
                                 std::to_string(operation.pid));
            return WifiOperationResult::Running;
        }
        resetOperation(operation);
        return WifiOperationResult::Succeeded;
    }
    if (result < 0 && errno != EINTR) {
        recordWifiDiagnostic(std::string(operation.startsNetworkServices
            ? "systemd-start" : "radio-command") +
            " wait-failed errno=" + std::to_string(errno));
        resetOperation(operation);
        return WifiOperationResult::Failed;
    }
    if (std::chrono::steady_clock::now() < operation.deadline)
        return WifiOperationResult::Running;
    recordWifiDiagnostic(std::string(operation.startsNetworkServices
        ? "systemd-start" : "radio-command") +
        " timed-out stage=" + std::to_string(operation.stage));
    stopOperation(operation);
    resetOperation(operation);
    return WifiOperationResult::TimedOut;
}

void cancelWifiOperation(WifiOperation& operation) {
    if (operation.pid > 0) {
        recordWifiDiagnostic(std::string(operation.startsNetworkServices
            ? "systemd-start" : "radio-command") +
            " cancelled stage=" + std::to_string(operation.stage));
    }
    stopOperation(operation);
    resetOperation(operation);
}

WifiReading readWifiStatus() {
    WifiReading reading;

    int pipefd[2];
    if (pipe(pipefd) != 0) return reading;

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return reading;
    }

    if (pid == 0) {
        (void)setpgid(0, 0);
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(127);
        close(pipefd[1]);
        execl("/usr/bin/connmanctl", "connmanctl", "technologies",
              static_cast<char*>(nullptr));
        _exit(127);
    }

    close(pipefd[1]);
    (void)setpgid(pid, pid);
    const int oldFlags = fcntl(pipefd[0], F_GETFL, 0);
    if (oldFlags >= 0)
        (void)fcntl(pipefd[0], F_SETFL, oldFlags | O_NONBLOCK);
    char output[4096];
    size_t used = 0;
    bool finished = false;
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(300);
    while (!finished && used + 1 < sizeof(output)) {
        pollfd descriptor{pipefd[0], POLLIN | POLLHUP, 0};
        const int remaining = static_cast<int>(std::chrono::duration_cast<
            std::chrono::milliseconds>(deadline -
                                      std::chrono::steady_clock::now()).count());
        if (remaining <= 0) break;
        const int ready = poll(&descriptor, 1, std::min(remaining, 100));
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) break;
        if (ready > 0) {
            for (;;) {
                ssize_t n = read(pipefd[0], output + used,
                                 sizeof(output) - used - 1);
                if (n > 0) {
                    used += static_cast<size_t>(n);
                    if (used + 1 >= sizeof(output)) finished = true;
                } else if (n == 0) {
                    finished = true;
                    break;
                } else if (errno == EINTR) {
                    continue;
                } else {
                    if (errno != EAGAIN && errno != EWOULDBLOCK)
                        finished = true;
                    break;
                }
            }
        }
    }
    close(pipefd[0]);
    output[used] = '\0';

    int status = 0;
    if (!finished) {
        reading.commandTimedOut = true;
        (void)kill(-pid, SIGKILL);
        (void)kill(pid, SIGKILL);
    }
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited != pid) return reading;
    if (WIFEXITED(status)) reading.commandExitCode = WEXITSTATUS(status);
    reading.commandSucceeded = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!reading.commandSucceeded)
        return reading;

    const char* wifi = std::strstr(
        output, "/net/connman/technology/wifi");
    if (!wifi) return reading;
    reading.technologyFound = true;

    const char* nextTechnology = std::strstr(wifi + 1, "\n/");
    const char* sectionEnd = nextTechnology ? nextTechnology : output + used;

    const char* poweredOn = std::strstr(wifi, "Powered = True");
    const char* poweredOff = std::strstr(wifi, "Powered = False");
    const char* connected = std::strstr(wifi, "Connected = True");
    const char* disconnected = std::strstr(wifi, "Connected = False");

    if (poweredOn && poweredOn < sectionEnd) {
        reading.powered = true;
        reading.powerKnown = true;
    } else if (poweredOff && poweredOff < sectionEnd) {
        reading.powered = false;
        reading.powerKnown = true;
    }

    if (connected && connected < sectionEnd) {
        reading.status = WifiStatus::Connected;
    } else if (disconnected && disconnected < sectionEnd) {
        reading.status = WifiStatus::Disconnected;
    }

    return reading;
}

WifiInterfaceInfo readWifiInterfaceInfo() {
    WifiInterfaceInfo info;
    ifaddrs* interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0) return info;
    for (ifaddrs* current = interfaces; current; current = current->ifa_next) {
        if (!current->ifa_name ||
            std::strncmp(current->ifa_name, "wlan", 4) != 0)
            continue;
        if (current->ifa_addr && current->ifa_addr->sa_family == AF_INET) {
            char address[INET_ADDRSTRLEN]{};
            const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(
                current->ifa_addr);
            if (inet_ntop(AF_INET, &ipv4->sin_addr, address,
                          sizeof(address)))
                info.ipAddress = address;
        }
    }
    freeifaddrs(interfaces);

    const int socketFd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (socketFd >= 0) {
        ifreq request{};
        std::strncpy(request.ifr_name, "wlan0", IFNAMSIZ - 1);
        if (ioctl(socketFd, SIOCGIFHWADDR, &request) == 0) {
            const auto* bytes = reinterpret_cast<const unsigned char*>(
                request.ifr_hwaddr.sa_data);
            char address[18]{};
            std::snprintf(address, sizeof(address), "%02X:%02X:%02X:%02X:%02X:%02X",
                bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], bytes[5]);
            info.macAddress = address;
        }
        close(socketFd);
    }
    return info;
}

bool forgetWifiNetwork(const std::string& helperPath,
                       const std::string& servicePath) {
    constexpr const char* prefix = "/net/connman/service/";
    const bool validPrefix =
        servicePath.compare(0, std::strlen(prefix), prefix) == 0;
    const std::string identifier = validPrefix
        ? servicePath.substr(std::strlen(prefix)) : std::string();
    if (identifier.compare(0, 5, "wifi_") != 0 ||
        identifier.find('/') != std::string::npos ||
        servicePath.find_first_of("\r\n\t") != std::string::npos)
        return false;
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        execl("/usr/bin/python3", "python3", helperPath.c_str(),
              "forget", servicePath.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}


WifiScanResult loadWifiNetworks(const std::string& helperPath, bool scan) {
    WifiScanResult result;

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        result.error = WifiScanError::StartFailed;
        return result;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        result.error = WifiScanError::StartFailed;
        return result;
    }

    if (pid == 0) {
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[0]);
        close(pipefd[1]);

        const char* command = scan ? "ui-scan" : "ui-list";
        execl("/usr/bin/python3", "python3",
              helperPath.c_str(), command,
              static_cast<char*>(nullptr));
        _exit(127);
    }

    close(pipefd[1]);

    std::string output;
    char buffer[512];
    ssize_t count;
    while ((count = read(pipefd[0], buffer, sizeof(buffer))) > 0) {
        output.append(buffer, static_cast<size_t>(count));
    }
    close(pipefd[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            result.error = WifiScanError::HelperFailed;
            return result;
        }
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        result.error = WifiScanError::ScanFailed;
        return result;
    }

    std::istringstream lines(output);
    std::string line;

    while (std::getline(lines, line)) {
        if (line.empty()) continue;

        std::istringstream fields(line);
        WifiNetwork network;
        std::string strength;

        std::string favorite;
        if (!std::getline(fields, network.path, '\t') ||
            !std::getline(fields, network.name, '\t') ||
            !std::getline(fields, strength, '\t') ||
            !std::getline(fields, network.security, '\t') ||
            !std::getline(fields, network.state, '\t') ||
            !std::getline(fields, favorite)) {
            continue;
        }

        try {
            network.strength = std::stoi(strength);
        } catch (...) {
            network.strength = 0;
        }
        network.saved = favorite == "1";

        result.networks.push_back(std::move(network));
    }

    return result;
}


bool startWifiConnection(WifiConnection& connection,
                         const std::string& helperPath,
                         const WifiNetwork& network,
                         const std::string& password) {
    if (connection.pid > 0) return false;

    int inputPipe[2] = {-1, -1};
    int outputPipe[2] = {-1, -1};
    if (pipe(inputPipe) != 0) return false;
    if (pipe(outputPipe) != 0) {
        close(inputPipe[0]);
        close(inputPipe[1]);
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(inputPipe[0]); close(inputPipe[1]);
        close(outputPipe[0]); close(outputPipe[1]);
        return false;
    }

    if (pid == 0) {
        dup2(inputPipe[0], STDIN_FILENO);
        dup2(outputPipe[1], STDOUT_FILENO);
        dup2(outputPipe[1], STDERR_FILENO);
        close(inputPipe[0]); close(inputPipe[1]);
        close(outputPipe[0]); close(outputPipe[1]);

        execl("/usr/bin/python3", "python3", helperPath.c_str(),
              "connect", network.path.c_str(),
              static_cast<char*>(nullptr));
        _exit(127);
    }

    close(inputPipe[0]);
    close(outputPipe[1]);

    std::string secret = password + "\n";
    size_t sent = 0;
    while (sent < secret.size()) {
        ssize_t n = write(inputPipe[1], secret.data() + sent,
                          secret.size() - sent);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        sent += static_cast<size_t>(n);
    }
    close(inputPipe[1]);
    std::fill(secret.begin(), secret.end(), '\0');

    int flags = fcntl(outputPipe[0], F_GETFL, 0);
    if (flags >= 0) fcntl(outputPipe[0], F_SETFL, flags | O_NONBLOCK);

    connection.pid = pid;
    connection.outputFd = outputPipe[0];
    connection.outputText.clear();
    return true;
}

WifiConnectionResult pollWifiConnection(WifiConnection& connection) {
    if (connection.pid <= 0) return WifiConnectionResult::Idle;

    char buffer[256];
    for (;;) {
        ssize_t n = read(connection.outputFd, buffer, sizeof(buffer));
        if (n > 0) {
            connection.outputText.append(buffer, static_cast<size_t>(n));
            if (connection.outputText.size() > 1024)
                connection.outputText.erase(
                    0, connection.outputText.size() - 1024);
        } else {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
    }

    int status = 0;
    pid_t result = waitpid(connection.pid, &status, WNOHANG);
    if (result == 0) return WifiConnectionResult::Running;

    // The helper may have written its final output after the first pipe
    // drain but before waitpid observed its exit. Capture that output.
    for (;;) {
        ssize_t n = read(connection.outputFd, buffer, sizeof(buffer));
        if (n > 0) {
            connection.outputText.append(buffer, static_cast<size_t>(n));
            if (connection.outputText.size() > 1024)
                connection.outputText.erase(
                    0, connection.outputText.size() - 1024);
        } else {
            if (n < 0 && errno == EINTR) continue;
            break;
        }
    }

    close(connection.outputFd);
    connection.outputFd = -1;
    connection.pid = -1;

    const bool connected =
        result > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
        connection.outputText.find("CONNECTED") != std::string::npos;
    const bool needsPassword =
        result > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 3 &&
        connection.outputText.find("NEEDS_PASSWORD") != std::string::npos;

    if (!connected && !needsPassword) {
        std::fprintf(stderr, "Retro KiddOS: Wi-Fi connection helper failed: %s\n",
                     connection.outputText.c_str());
    }

    connection.outputText.clear();
    if (connected) return WifiConnectionResult::Connected;
    if (needsPassword) return WifiConnectionResult::NeedsPassword;
    return WifiConnectionResult::Failed;
}

void cancelWifiConnection(WifiConnection& connection) {
    if (connection.pid > 0) {
        kill(connection.pid, SIGTERM);
        int status = 0;
        const auto deadline = std::chrono::steady_clock::now() +
            std::chrono::seconds(1);
        bool reaped = false;
        while (std::chrono::steady_clock::now() < deadline) {
            const pid_t result = waitpid(connection.pid, &status, WNOHANG);
            if (result == connection.pid ||
                (result < 0 && errno == ECHILD)) {
                reaped = true;
                break;
            }
            if (result < 0 && errno != EINTR)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (!reaped) {
            kill(connection.pid, SIGKILL);
            while (waitpid(connection.pid, &status, 0) < 0 &&
                   errno == EINTR) {}
        }
        connection.pid = -1;
    }
    if (connection.outputFd >= 0) {
        close(connection.outputFd);
        connection.outputFd = -1;
    }
    connection.outputText.clear();
}

} // namespace KiddosServices
