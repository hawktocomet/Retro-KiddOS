// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerSession.hpp"

#include "PlayerAddressAllocator.hpp"
#include "PlayerRegistrationUdp.hpp"

#include <arpa/inet.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <cerrno>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

constexpr std::uint16_t RegistrationPort = 39999;

std::string interfaceMacAddress(const char* interfaceName) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return {};

    ifreq request{};
    std::strncpy(request.ifr_name, interfaceName,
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

bool runIp(const std::vector<std::string>& args) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>("ip"));
        for (const auto& arg : args)
            argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp("ip", argv.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool assignClientAddress(DirectLinkSession& link,
                         const std::string& address) {
    if (address.rfind("10.0.0.", 0) != 0 ||
        address == "10.0.0.1" || address == "10.0.0.254")
        return false;

    if (!runIp({"address", "del", "10.0.0.254/24",
                "dev", link.interfaceName}))
        return false;

    link.localAddress.clear();
    if (!runIp({"address", "add", address + "/24",
                "dev", link.interfaceName}))
        return false;

    link.localAddress = address;
    return true;
}

bool waitForStopOrDelay(const std::atomic<bool>& stopRequested,
                        std::chrono::milliseconds duration) {
    const auto end = std::chrono::steady_clock::now() + duration;
    while (!stopRequested.load() &&
           std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    return stopRequested.load();
}

} // namespace

MultiplayerSession::~MultiplayerSession() {
    stop();
}

void MultiplayerSession::publish(
    SessionState state, unsigned int playerNumber,
    unsigned int connectedPlayers, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    status_.state = state;
    status_.playerNumber = playerNumber;
    status_.connectedPlayers = connectedPlayers;
    status_.message = message;
}

SessionStatus MultiplayerSession::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

void MultiplayerSession::start() {
    if (worker_.joinable()) return;
    stopRequested_.store(false);
    publish(SessionState::Searching, 0, 0, "FINDING PLAYERS...");
    worker_ = std::thread(&MultiplayerSession::run, this);
}

void MultiplayerSession::stop() {
    stopRequested_.store(true);
    if (worker_.joinable()) worker_.join();
    publish(SessionState::Idle, 0, 0, "PRESS R TO PLAY TOGETHER");
}

void MultiplayerSession::run() {
    // The first device that successfully creates the access point is Player 1.
    if (startDirectLink(link_, DirectLinkRole::Host)) {
        const int server = createRegistrationServerSocket(
            RegistrationPort, "10.0.0.1");
        if (server >= 0) {
            timeval timeout{};
            timeout.tv_sec = 0;
            timeout.tv_usec = 250000;
            setsockopt(server, SOL_SOCKET, SO_RCVTIMEO,
                       &timeout, sizeof(timeout));

            PlayerAddressAllocator allocator;
            publish(SessionState::Hosting, 1, 1, "PLAYER 1  •  WAITING FOR FRIENDS");

            while (!stopRequested_.load() && directLinkIsReady(link_)) {
                processRegistrationDatagram(server, allocator);
                publish(SessionState::Hosting, 1,
                        1 + static_cast<unsigned int>(allocator.activeLeases()),
                        allocator.activeLeases() == 0
                            ? "PLAYER 1  •  WAITING FOR FRIENDS"
                            : "PLAYER 1  •  PLAYERS CONNECTED");
            }

            close(server);
            stopDirectLink(link_);
            if (!stopRequested_.load())
                publish(SessionState::Failed, 0, 0, "CONNECTION LOST");
            return;
        }
        stopDirectLink(link_);
    }

    if (stopRequested_.load()) return;

    // A device that cannot host joins the first available Player 1.
    publish(SessionState::Joining, 0, 0, "JOINING PLAYER 1...");
    if (!startDirectLink(link_, DirectLinkRole::Client)) {
        if (!stopRequested_.load())
            publish(SessionState::Failed, 0, 0, "NO PLAYER FOUND");
        return;
    }

    const std::string mac = interfaceMacAddress("p2p0");
    RegistrationResponse assignment;
    for (int attempt = 0; attempt < 12 && !stopRequested_.load(); ++attempt) {
        assignment = requestPlayerAssignment(
            "10.0.0.1", RegistrationPort, mac, 750);
        if (assignment.accepted) break;
        waitForStopOrDelay(stopRequested_, std::chrono::milliseconds(250));
    }

    if (!assignment.accepted ||
        !assignClientAddress(link_, assignment.address)) {
        stopDirectLink(link_);
        if (!stopRequested_.load())
            publish(SessionState::Failed, 0, 0, "COULDN'T JOIN PLAYER 1");
        return;
    }

    publish(SessionState::Connected, assignment.playerNumber, 0,
            "CONNECTED  •  PLAYER " +
                std::to_string(assignment.playerNumber));

    while (!stopRequested_.load() && directLinkIsReady(link_))
        waitForStopOrDelay(stopRequested_, std::chrono::milliseconds(500));

    stopDirectLink(link_);
    if (!stopRequested_.load())
        publish(SessionState::Failed, 0, 0, "CONNECTION LOST");
}

} // namespace KiddosMultiplayer
