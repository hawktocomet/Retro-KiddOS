// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/PlayerRegistrationHandler.hpp"
#include "../services/PlayerRegistrationProtocol.hpp"

#include <cstdio>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

RegistrationResponse sendRequest(
    const char* mac, PlayerAddressAllocator& allocator) {
    const auto request = encodeRegistrationRequest({mac});
    std::vector<std::uint8_t> responsePacket;

    if (!handleRegistrationPacket(request, allocator, responsePacket))
        return {};

    RegistrationResponse response;
    if (!decodeRegistrationResponse(responsePacket, response))
        return {};

    return response;
}

void testConnectionOrder() {
    PlayerAddressAllocator allocator;

    const auto first = sendRequest("02:00:00:00:00:01", allocator);
    const auto second = sendRequest("02:00:00:00:00:02", allocator);
    const auto third = sendRequest("02:00:00:00:00:03", allocator);

    check(first.accepted && first.playerNumber == 2 &&
              first.address == "10.0.0.2",
          "first joining client receives Player 2");

    check(second.accepted && second.playerNumber == 3 &&
              second.address == "10.0.0.3",
          "second joining client receives Player 3");

    check(third.accepted && third.playerNumber == 4 &&
              third.address == "10.0.0.4",
          "third joining client receives Player 4");
}

void testReconnect() {
    PlayerAddressAllocator allocator;

    const auto first = sendRequest("02:00:00:00:00:11", allocator);
    const auto reconnect = sendRequest("02:00:00:00:00:11", allocator);

    check(first.accepted && reconnect.accepted &&
              first.playerNumber == reconnect.playerNumber &&
              first.address == reconnect.address,
          "reconnecting client retains its existing assignment");

    check(allocator.activeLeases() == 1,
          "reconnect does not create a duplicate lease");
}

void testInvalidPacket() {
    PlayerAddressAllocator allocator;
    std::vector<std::uint8_t> response;

    check(!handleRegistrationPacket({1, 2, 3}, allocator, response),
          "malformed registration packet is rejected");

    check(allocator.activeLeases() == 0,
          "malformed packet does not allocate a player");
}

} // namespace

int main() {
    testConnectionOrder();
    testReconnect();
    testInvalidPacket();

    return failures == 0 ? 0 : 1;
}
