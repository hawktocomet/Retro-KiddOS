// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "PlayerAddressAllocator.hpp"
#include "PlayerRegistrationProtocol.hpp"

#include <cstdint>
#include <string>

namespace KiddosMultiplayer {

int createRegistrationServerSocket(
    std::uint16_t port,
    const std::string& bindAddress = "0.0.0.0");

std::uint16_t registrationSocketPort(int socketFd);

bool processRegistrationDatagram(
    int socketFd,
    PlayerAddressAllocator& allocator);

RegistrationResponse requestPlayerAssignment(
    const std::string& serverAddress,
    std::uint16_t port,
    const std::string& clientId,
    int timeoutMilliseconds = 1500);

} // namespace KiddosMultiplayer
