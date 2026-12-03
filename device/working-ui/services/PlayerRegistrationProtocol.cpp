// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "PlayerRegistrationProtocol.hpp"

#include <arpa/inet.h>
#include <cstdio>

namespace KiddosMultiplayer {
namespace {

constexpr std::uint8_t Magic[] = {'K', 'D', 'P', '1'};
constexpr std::uint8_t Version = 1;
constexpr std::uint8_t RequestType = 1;
constexpr std::uint8_t ResponseType = 2;
constexpr std::size_t RequestSize = 12;
constexpr std::size_t ResponseSize = 13;

bool hasHeader(const std::vector<std::uint8_t>& packet,
               std::size_t expectedSize,
               std::uint8_t expectedType) {
    if (packet.size() != expectedSize) return false;

    for (std::size_t i = 0; i < sizeof(Magic); ++i) {
        if (packet[i] != Magic[i]) return false;
    }

    return packet[4] == Version && packet[5] == expectedType;
}

bool parseMac(const std::string& text, std::uint8_t bytes[6]) {
    unsigned int values[6] = {};
    char trailing = 0;

    if (std::sscanf(text.c_str(), "%2x:%2x:%2x:%2x:%2x:%2x%c",
                    &values[0], &values[1], &values[2],
                    &values[3], &values[4], &values[5],
                    &trailing) != 6)
        return false;

    for (std::size_t i = 0; i < 6; ++i) {
        if (values[i] > 255) return false;
        bytes[i] = static_cast<std::uint8_t>(values[i]);
    }

    return true;
}

std::string formatMac(const std::uint8_t bytes[6]) {
    char text[18] = {};
    std::snprintf(text, sizeof(text),
                  "%02x:%02x:%02x:%02x:%02x:%02x",
                  bytes[0], bytes[1], bytes[2],
                  bytes[3], bytes[4], bytes[5]);
    return text;
}

} // namespace

std::vector<std::uint8_t> encodeRegistrationRequest(
    const RegistrationRequest& request) {
    std::uint8_t mac[6] = {};
    if (!parseMac(request.clientId, mac)) return {};

    std::vector<std::uint8_t> packet(RequestSize);
    for (std::size_t i = 0; i < sizeof(Magic); ++i)
        packet[i] = Magic[i];

    packet[4] = Version;
    packet[5] = RequestType;

    for (std::size_t i = 0; i < 6; ++i)
        packet[6 + i] = mac[i];

    return packet;
}

bool decodeRegistrationRequest(
    const std::vector<std::uint8_t>& packet,
    RegistrationRequest& request) {
    if (!hasHeader(packet, RequestSize, RequestType)) return false;

    request.clientId = formatMac(packet.data() + 6);
    return true;
}

std::vector<std::uint8_t> encodeRegistrationResponse(
    const RegistrationResponse& response) {
    if (response.accepted &&
        (response.playerNumber < 2 ||
         response.playerNumber > MaximumPlayerNumber))
        return {};

    std::uint8_t address[4] = {};
    if (response.accepted &&
        inet_pton(AF_INET, response.address.c_str(), address) != 1)
        return {};

    std::vector<std::uint8_t> packet(ResponseSize);
    for (std::size_t i = 0; i < sizeof(Magic); ++i)
        packet[i] = Magic[i];

    packet[4] = Version;
    packet[5] = ResponseType;
    packet[6] = response.accepted ? 1 : 0;
    packet[7] = static_cast<std::uint8_t>(
        response.playerNumber >> 8);
    packet[8] = static_cast<std::uint8_t>(
        response.playerNumber);

    for (std::size_t i = 0; i < 4; ++i)
        packet[9 + i] = address[i];

    return packet;
}

bool decodeRegistrationResponse(
    const std::vector<std::uint8_t>& packet,
    RegistrationResponse& response) {
    if (!hasHeader(packet, ResponseSize, ResponseType))
        return false;

    if (packet[6] > 1) return false;

    const unsigned int player =
        (static_cast<unsigned int>(packet[7]) << 8) | packet[8];

    if (packet[6] == 0) {
        if (player != 0 || packet[9] != 0 || packet[10] != 0 ||
            packet[11] != 0 || packet[12] != 0)
            return false;

        response = {};
        return true;
    }

    if (player < 2 || player > MaximumPlayerNumber) return false;

    char address[INET_ADDRSTRLEN] = {};
    if (!inet_ntop(AF_INET, packet.data() + 9,
                   address, sizeof(address)))
        return false;

    response.accepted = true;
    response.playerNumber = player;
    response.address = address;
    return true;
}

} // namespace KiddosMultiplayer
