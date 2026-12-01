// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/PlayerRegistrationUdp.hpp"

#include <cstdio>
#include <thread>
#include <unistd.h>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void testUdpRegistration() {
    const int server = createRegistrationServerSocket(0, "127.0.0.1");
    check(server >= 0, "UDP registration server socket opens");
    if (server < 0) return;

    const auto port = registrationSocketPort(server);
    check(port != 0, "server receives an ephemeral UDP port");

    PlayerAddressAllocator allocator;

    std::thread serverThread([&]() {
        for (int i = 0; i < 3; ++i)
            processRegistrationDatagram(server, allocator);
    });

    const auto first = requestPlayerAssignment(
        "127.0.0.1", port, "02:00:00:00:00:01");
    const auto second = requestPlayerAssignment(
        "127.0.0.1", port, "02:00:00:00:00:02");
    const auto third = requestPlayerAssignment(
        "127.0.0.1", port, "02:00:00:00:00:03");

    serverThread.join();
    close(server);

    check(first.accepted && first.playerNumber == 2 &&
              first.address == "10.0.0.2",
          "first UDP client receives Player 2 assignment");

    check(second.accepted && second.playerNumber == 3 &&
              second.address == "10.0.0.3",
          "second UDP client receives Player 3 assignment");

    check(third.accepted && third.playerNumber == 4 &&
              third.address == "10.0.0.4",
          "third UDP client receives Player 4 assignment");

    check(allocator.activeLeases() == 3,
          "host tracks all three UDP client leases");
}

void testInvalidClient() {
    const auto response = requestPlayerAssignment(
        "127.0.0.1", 1, "invalid-mac", 100);

    check(!response.accepted,
          "invalid client identity is not assigned a player");
}

} // namespace

int main() {
    testUdpRegistration();
    testInvalidClient();

    return failures == 0 ? 0 : 1;
}
