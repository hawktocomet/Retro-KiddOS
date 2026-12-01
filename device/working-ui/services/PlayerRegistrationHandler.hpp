// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "PlayerAddressAllocator.hpp"

#include <cstdint>
#include <vector>

namespace KiddosMultiplayer {

bool handleRegistrationPacket(
    const std::vector<std::uint8_t>& requestPacket,
    PlayerAddressAllocator& allocator,
    std::vector<std::uint8_t>& responsePacket);

} // namespace KiddosMultiplayer
