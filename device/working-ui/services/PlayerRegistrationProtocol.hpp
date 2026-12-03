// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace KiddosMultiplayer {

inline constexpr unsigned int MaximumPlayerNumber = 3;

struct RegistrationRequest {
    std::string clientId;
};

struct RegistrationResponse {
    bool accepted = false;
    unsigned int playerNumber = 0;
    std::string address;
};

std::vector<std::uint8_t> encodeRegistrationRequest(
    const RegistrationRequest& request);
bool decodeRegistrationRequest(
    const std::vector<std::uint8_t>& packet,
    RegistrationRequest& request);

std::vector<std::uint8_t> encodeRegistrationResponse(
    const RegistrationResponse& response);
bool decodeRegistrationResponse(
    const std::vector<std::uint8_t>& packet,
    RegistrationResponse& response);

} // namespace KiddosMultiplayer
