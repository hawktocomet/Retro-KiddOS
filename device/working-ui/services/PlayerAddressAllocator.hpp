// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <map>
#include <optional>
#include <string>

namespace KiddosMultiplayer {

struct PlayerLease {
    unsigned int playerNumber = 0;
    std::string address;
};

class PlayerAddressAllocator {
public:
    std::optional<PlayerLease> acquire(const std::string& clientId);
    bool release(const std::string& clientId);
    std::size_t activeLeases() const;

private:
    std::map<std::string, PlayerLease> leases;
};

} // namespace KiddosMultiplayer
