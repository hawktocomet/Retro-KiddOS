// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "PlayerRegistrationHandler.hpp"

#include "PlayerRegistrationProtocol.hpp"

namespace KiddosMultiplayer {

bool handleRegistrationPacket(
    const std::vector<std::uint8_t>& requestPacket,
    PlayerAddressAllocator& allocator,
    std::vector<std::uint8_t>& responsePacket) {
    RegistrationRequest request;
    if (!decodeRegistrationRequest(requestPacket, request))
        return false;

    const auto lease = allocator.acquire(request.clientId);

    RegistrationResponse response;
    if (lease) {
        response.accepted = true;
        response.playerNumber = lease->playerNumber;
        response.address = lease->address;
    }

    responsePacket = encodeRegistrationResponse(response);
    return !responsePacket.empty();
}

} // namespace KiddosMultiplayer
