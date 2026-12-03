// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/PlayerRegistrationProtocol.hpp"

#include <cstdio>
#include <vector>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void testRequestRoundTrip() {
    RegistrationRequest original{"02:11:22:33:44:55"};
    const auto packet = encodeRegistrationRequest(original);

    check(packet.size() == 12, "registration request has fixed packet size");

    RegistrationRequest decoded;
    check(decodeRegistrationRequest(packet, decoded),
          "valid registration request decodes");
    check(decoded.clientId == original.clientId,
          "registration request preserves client MAC");
}

void testInvalidRequest() {
    check(encodeRegistrationRequest({"not-a-mac"}).empty(),
          "invalid MAC cannot be encoded");

    RegistrationRequest decoded;
    check(!decodeRegistrationRequest({1, 2, 3}, decoded),
          "truncated request is rejected");

    auto packet = encodeRegistrationRequest({"02:11:22:33:44:55"});
    packet[4] = 99;
    check(!decodeRegistrationRequest(packet, decoded),
          "unsupported protocol version is rejected");
}

void testAcceptedResponse() {
    RegistrationResponse original{true, 3, "10.0.0.3"};
    const auto packet = encodeRegistrationResponse(original);

    check(packet.size() == 13, "registration response has fixed packet size");

    RegistrationResponse decoded;
    check(decodeRegistrationResponse(packet, decoded),
          "valid assignment response decodes");
    check(decoded.accepted, "assignment response is accepted");
    check(decoded.playerNumber == 3,
          "assignment response preserves player number");
    check(decoded.address == "10.0.0.3",
          "assignment response preserves assigned IP");
}

void testRejectedResponse() {
    RegistrationResponse original{};
    const auto packet = encodeRegistrationResponse(original);

    RegistrationResponse decoded;
    check(decodeRegistrationResponse(packet, decoded),
          "rejection response decodes");
    check(!decoded.accepted,
          "rejection response does not assign a player");
    check(decoded.playerNumber == 0 && decoded.address.empty(),
          "rejection response contains no assignment");
}

void testInvalidResponse() {
    check(encodeRegistrationResponse({true, 1, "10.0.0.1"}).empty(),
          "reserved player number cannot be assigned");

    check(encodeRegistrationResponse({true, 4, "10.0.0.4"}).empty(),
          "registration protocol enforces the three-player product limit");

    check(encodeRegistrationResponse({true, 2, "not-an-ip"}).empty(),
          "invalid assigned IP cannot be encoded");

    RegistrationResponse decoded;
    check(!decodeRegistrationResponse({1, 2, 3}, decoded),
          "truncated response is rejected");

    auto packet = encodeRegistrationResponse({true, 2, "10.0.0.2"});
    packet[6] = 7;
    check(!decodeRegistrationResponse(packet, decoded),
          "invalid response status is rejected");
}

} // namespace

int main() {
    testRequestRoundTrip();
    testInvalidRequest();
    testAcceptedResponse();
    testRejectedResponse();
    testInvalidResponse();

    return failures == 0 ? 0 : 1;
}
