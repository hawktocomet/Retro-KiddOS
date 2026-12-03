// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerNetwork.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <fcntl.h>
#include <ifaddrs.h>
#include <iterator>
#include <net/if.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <thread>
#include <chrono>
#include <signal.h>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

bool runPowerSaveCommand(const std::vector<const char*>& args) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const char* arg : args)
            argv.push_back(const_cast<char*>(arg));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool disableInterfacePowerSave(const std::string& interfaceName) {
    return runPowerSaveCommand(
        {"iw", "dev", interfaceName.c_str(), "set", "power_save", "off"});
}

bool runIp(const std::vector<std::string>& args) {
    pid_t pid = fork();
    if (pid < 0) return false;

    if (pid == 0) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>("ip"));
        for (const auto& arg : args)
            argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp("ip", argv.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool addressAssigned(const std::string& interfaceName,
                     const std::string& address) {
    ifaddrs* interfaces = nullptr;
    if (getifaddrs(&interfaces) != 0) return false;

    bool found = false;
    for (ifaddrs* item = interfaces; item; item = item->ifa_next) {
        if (!item->ifa_addr || interfaceName != item->ifa_name ||
            item->ifa_addr->sa_family != AF_INET)
            continue;

        char text[INET_ADDRSTRLEN] = {};
        auto* addr = reinterpret_cast<sockaddr_in*>(item->ifa_addr);
        if (inet_ntop(AF_INET, &addr->sin_addr, text, sizeof(text)) &&
            address == text) {
            found = true;
            break;
        }
    }

    freeifaddrs(interfaces);
    return found;
}

std::string interfaceMacAddress(const std::string& interfaceName) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return {};

    ifreq request{};
    std::strncpy(request.ifr_name, interfaceName.c_str(),
                 sizeof(request.ifr_name) - 1);
    if (ioctl(fd, SIOCGIFHWADDR, &request) != 0) {
        close(fd);
        return {};
    }
    close(fd);

    const auto* bytes = reinterpret_cast<const unsigned char*>(
        request.ifr_hwaddr.sa_data);
    char text[18]{};
    std::snprintf(text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x",
                  bytes[0], bytes[1], bytes[2],
                  bytes[3], bytes[4], bytes[5]);
    return text;
}

bool processExited(pid_t pid) {
    siginfo_t info{};
    if (waitid(P_PID, static_cast<id_t>(pid), &info,
               WEXITED | WNOHANG | WNOWAIT) != 0)
        return errno == ECHILD;
    return info.si_pid != 0;
}

bool p2p0HasWirelessAssociation() {
    FILE* command = popen("iw dev p2p0 link", "r");
    if (!command) return false;
    char output[256];
    bool connected = false;
    while (std::fgets(output, sizeof(output), command)) {
        if (std::strstr(output, "Connected to ")) {
            connected = true;
            break;
        }
    }
    pclose(command);
    return connected;
}

void terminateProcess(pid_t pid) {
    if (pid <= 0) return;

    kill(pid, SIGTERM);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(2);

    while (std::chrono::steady_clock::now() < deadline) {
        int status = 0;
        pid_t result = waitpid(pid, &status, WNOHANG);

        if (result == pid || (result < 0 && errno == ECHILD))
            return;

        if (result < 0 && errno != EINTR)
            return;

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    // Confirm the child is still ours and has not exited before escalation.
    int status = 0;
    pid_t result;
    do {
        result = waitpid(pid, &status, WNOHANG);
    } while (result < 0 && errno == EINTR);

    if (result == pid || (result < 0 && errno == ECHILD))
        return;
    if (result < 0)
        return;

    if (kill(pid, SIGKILL) != 0 && errno != ESRCH)
        return;

    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
}

bool writeConfig(int fd, const std::string& contents) {
    // mkstemp creates the file with restrictive permissions.
    if (fchmod(fd, S_IRUSR | S_IWUSR) != 0) return false;

    size_t written = 0;
    while (written < contents.size()) {
        ssize_t count = write(fd, contents.data() + written,
                              contents.size() - written);
        if (count < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        written += static_cast<size_t>(count);
    }

    return true;
}

bool interfaceIsUp(const std::string& interfaceName, bool& isUp) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;

    ifreq request{};
    std::strncpy(request.ifr_name, interfaceName.c_str(),
                 sizeof(request.ifr_name) - 1);

    const bool success = ioctl(fd, SIOCGIFFLAGS, &request) == 0;
    if (success)
        isUp = (request.ifr_flags & IFF_UP) != 0;

    close(fd);
    return success;
}

bool waitForSupplicantEvent(pid_t pid, int logFd,
                            const std::string& expectedEvent,
                            int timeoutMilliseconds,
                            const std::atomic<bool>* cancel) {
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(timeoutMilliseconds);
    std::string output;
    off_t offset = 0;
    char buffer[512];

    while (std::chrono::steady_clock::now() < deadline) {
        if ((cancel && cancel->load()) || processExited(pid)) return false;

        ssize_t count = pread(logFd, buffer, sizeof(buffer), offset);
        if (count > 0) {
            output.append(buffer, static_cast<size_t>(count));
            offset += count;
            if (output.find(expectedEvent) != std::string::npos)
                return true;
        } else if (count < 0 && errno != EINTR) {
            return false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    return false;
}

void restoreInterface(const std::string& interfaceName,
                      bool wasAlreadyUp) {
    if (!wasAlreadyUp)
        runIp({"link", "set", interfaceName, "down"});
}

} // namespace

DirectLinkConfig makeDirectLinkConfig(DirectLinkRole role) {
    DirectLinkConfig config;
    config.role = role;

    if (role == DirectLinkRole::Host) {
        config.localAddress = "10.0.0.1";
        config.peerAddress.clear();
        config.wpaConfig =
            "ap_scan=2\n"
            "network={\n"
            "    ssid=\"RetroPixelDirect\"\n"
            "    mode=2\n"
            "    frequency=2432\n"
            "    key_mgmt=WPA-PSK\n"
            "    psk=\"12345678\"\n"
            "    proto=RSN\n"
            "    pairwise=CCMP\n"
            "    group=CCMP\n"
            "}\n";
    } else {
        config.localAddress = "10.0.0.254";
        config.peerAddress = "10.0.0.1";
        config.wpaConfig =
            "network={\n"
            "    ssid=\"RetroPixelDirect\"\n"
            "    frequency=2432\n"
            "    key_mgmt=WPA-PSK\n"
            "    psk=\"12345678\"\n"
            "    proto=RSN\n"
            "    pairwise=CCMP\n"
            "    group=CCMP\n"
            "    scan_ssid=1\n"
            "}\n";
    }

    return config;
}

std::string provisionalClientAddress(const std::string& interfaceMac) {
    unsigned int octets[6]{};
    char trailing = 0;
    if (std::sscanf(interfaceMac.c_str(), "%2x:%2x:%2x:%2x:%2x:%2x%c",
                    &octets[0], &octets[1], &octets[2],
                    &octets[3], &octets[4], &octets[5], &trailing) != 6 ||
        std::any_of(std::begin(octets), std::end(octets),
                    [](unsigned int value) { return value > 255; }))
        return {};

    // Provisional addresses are only used to reach the host registration
    // service. Their MAC-derived values avoid two joining devices claiming
    // the same temporary address; the host assigns final Player 2/3 addresses
    // by registration arrival order.
    const unsigned int suffix = (octets[3] << 16) |
                                (octets[4] << 8) | octets[5];
    return "10.0.0." + std::to_string(100 + (suffix % 155));
}

bool clientAssociationSawPeer(const std::string& supplicantLog) {
    return supplicantLog.find("Trying to associate with ") !=
               std::string::npos ||
           supplicantLog.find("SSID 'RetroPixelDirect'") !=
               std::string::npos ||
           supplicantLog.find("SSID=\"RetroPixelDirect\"") !=
               std::string::npos ||
           supplicantLog.find("Associated with ") != std::string::npos ||
           supplicantLog.find("CTRL-EVENT-ASSOC-REJECT") !=
               std::string::npos ||
           supplicantLog.find("CTRL-EVENT-CONNECTED") !=
               std::string::npos;
}

bool startDirectLink(DirectLinkSession& session, DirectLinkRole role,
                     int timeoutMilliseconds,
                     const std::atomic<bool>* cancel) {
    if ((cancel && cancel->load()) || session.active ||
        session.processId > 0 || geteuid() != 0 ||
        timeoutMilliseconds <= 0)
        return false;

    DirectLinkConfig config = makeDirectLinkConfig(role);

    if (if_nametoindex(config.interfaceName.c_str()) == 0)
        return false;

    if (role == DirectLinkRole::Client) {
        config.localAddress =
            provisionalClientAddress(interfaceMacAddress(config.interfaceName));
        if (config.localAddress.empty()) return false;
    }

    // Do not claim or overwrite an address that may belong to another
    // process or an existing direct-link session.
    if (addressAssigned(config.interfaceName, config.localAddress))
        return false;

    bool interfaceWasUp = false;
    if (!interfaceIsUp(config.interfaceName, interfaceWasUp))
        return false;

    char path[] = "/tmp/kiddos-direct-link-XXXXXX";
    int tempFd = mkstemp(path);
    if (tempFd < 0) return false;

    if (!writeConfig(tempFd, config.wpaConfig)) {
        close(tempFd);
        unlink(path);
        return false;
    }
    close(tempFd);

    if (!runIp({"link", "set", config.interfaceName, "up"})) {
        unlink(path);
        return false;
    }

    if (!runIp({"address", "add", config.localAddress + "/24",
                "dev", config.interfaceName})) {
        restoreInterface(config.interfaceName, interfaceWasUp);
        unlink(path);
        return false;
    }

    if (!disableInterfacePowerSave(config.interfaceName)) {
        std::fprintf(stderr,
            "KiddOS: warning: could not disable %s power save before association\n",
            config.interfaceName.c_str());
    }

    char logPath[] = "/tmp/kiddos-direct-link-log-XXXXXX";
    int logFd = mkstemp(logPath);
    if (logFd < 0) {
        runIp({"address", "del", config.localAddress + "/24",
               "dev", config.interfaceName});
        restoreInterface(config.interfaceName, interfaceWasUp);
        unlink(path);
        return false;
    }

    if (fchmod(logFd, S_IRUSR | S_IWUSR) != 0) {
        close(logFd);
        unlink(logPath);
        runIp({"address", "del", config.localAddress + "/24",
               "dev", config.interfaceName});
        restoreInterface(config.interfaceName, interfaceWasUp);
        unlink(path);
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(logFd);
        unlink(logPath);
        runIp({"address", "del", config.localAddress + "/24",
               "dev", config.interfaceName});
        restoreInterface(config.interfaceName, interfaceWasUp);
        unlink(path);
        return false;
    }

    if (pid == 0) {
        dup2(logFd, STDOUT_FILENO);
        dup2(logFd, STDERR_FILENO);
        close(logFd);

        execlp("wpa_supplicant", "wpa_supplicant", "-dd",
               "-Dnl80211", "-i", config.interfaceName.c_str(),
               "-c", path, static_cast<char*>(nullptr));
        _exit(127);
    }

    const std::string expectedEvent =
        role == DirectLinkRole::Host
            ? "AP-ENABLED"
            : "CTRL-EVENT-CONNECTED";
    const bool linkReady =
        waitForSupplicantEvent(pid, logFd, expectedEvent,
                               timeoutMilliseconds, cancel);
    close(logFd);

    bool associationReady = linkReady;
    if (linkReady && role == DirectLinkRole::Client) {
        const auto associationDeadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(1500);
        associationReady = false;
        while (std::chrono::steady_clock::now() < associationDeadline) {
            if ((cancel && cancel->load()) || processExited(pid)) break;
            if (p2p0HasWirelessAssociation()) {
                associationReady = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    if (!associationReady) {
        terminateProcess(pid);
        if (role == DirectLinkRole::Client) {
            std::ifstream log(logPath);
            std::ostringstream contents;
            contents << log.rdbuf();
            session.peerObserved = session.peerObserved ||
                clientAssociationSawPeer(contents.str());
            std::fprintf(stderr,
                "KiddOS: client association incomplete within %d ms; peer_observed=%s\n",
                timeoutMilliseconds,
                session.peerObserved ? "true" : "false");
        }
        runIp({"address", "del", config.localAddress + "/24",
               "dev", config.interfaceName});
        restoreInterface(config.interfaceName, interfaceWasUp);
        unlink(path);
        unlink(logPath);
        return false;
    }

    session.processId = static_cast<int>(pid);
    session.configPath = path;
    session.logPath = logPath;
    session.localAddress = config.localAddress;
    session.peerAddress = config.peerAddress;
    session.interfaceName = config.interfaceName;
    session.interfaceWasUp = interfaceWasUp;
    session.active = true;
    if (role == DirectLinkRole::Client)
        session.peerObserved = true;
    return true;
}

namespace {

void resetDirectLinkSession(DirectLinkSession& session,
                            bool terminateChild) {
    if (session.processId > 0) {
        const pid_t pid = static_cast<pid_t>(session.processId);
        if (terminateChild) {
            terminateProcess(pid);
        } else {
            int status = 0;
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        }
    }

    if (!session.localAddress.empty() && !session.interfaceName.empty()) {
        runIp({"address", "del", session.localAddress + "/24",
               "dev", session.interfaceName});
        restoreInterface(session.interfaceName, session.interfaceWasUp);
    }

    if (!session.configPath.empty())
        unlink(session.configPath.c_str());
    if (!session.logPath.empty())
        unlink(session.logPath.c_str());

    session.processId = -1;
    session.configPath.clear();
    session.logPath.clear();
    session.localAddress.clear();
    session.peerAddress.clear();
    session.interfaceName.clear();
    session.interfaceWasUp = false;
    session.active = false;
    session.peerObserved = false;
}

} // namespace

void stopDirectLink(DirectLinkSession& session) {
    resetDirectLinkSession(session, true);
}

bool directLinkIsReady(DirectLinkSession& session) {
    if (!session.active || session.processId <= 0) return false;

    const pid_t pid = static_cast<pid_t>(session.processId);
    if (processExited(pid)) {
        resetDirectLinkSession(session, false);
        return false;
    }
    if (!addressAssigned(session.interfaceName, session.localAddress))
        return false;

    // This function validates only our local direct-link interface.
    // Peer reachability is determined by the session's TCP control channel
    // and its heartbeat protocol. A single missed ICMP packet must never tear
    // down an otherwise healthy multiplayer session.
    return true;
}

} // namespace KiddosMultiplayer
