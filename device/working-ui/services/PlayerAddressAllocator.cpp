// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "PlayerAddressAllocator.hpp"

namespace KiddosMultiplayer {

std::optional<PlayerLease> PlayerAddressAllocator::acquire(
    const std::string& clientId) {
    if (clientId.empty()) return std::nullopt;

    const auto existing = leases.find(clientId);
    if (existing != leases.end()) return existing->second;

    // Player 1 hosts; two joining devices preserve three-device support.
    for (unsigned int player = 2; player <= 3; ++player) {
        bool occupied = false;

        for (const auto& entry : leases) {
            if (entry.second.playerNumber == player) {
                occupied = true;
                break;
            }
        }

        if (!occupied) {
            PlayerLease lease;
            lease.playerNumber = player;
            lease.address = "10.0.0." + std::to_string(player);
            leases.emplace(clientId, lease);
            return lease;
        }
    }

    return std::nullopt;
}

bool PlayerAddressAllocator::release(const std::string& clientId) {
    return leases.erase(clientId) != 0;
}

std::size_t PlayerAddressAllocator::activeLeases() const {
    return leases.size();
}

} // namespace KiddosMultiplayer
