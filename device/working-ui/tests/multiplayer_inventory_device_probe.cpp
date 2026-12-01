#include "../services/MultiplayerInventory.hpp"

#include <iostream>

int main() {
    const auto inventory = KiddosMultiplayer::scanLocalInventory();

    std::cout << "Device: " << inventory.deviceId << '\n';
    std::cout << "Installed multiplayer games: "
              << inventory.games.size() << '\n';

    for (const auto& game : inventory.games) {
        std::cout << "Game: " << game.gameId << '\n';
        std::cout << "ROM SHA256: " << game.romSha256 << '\n';
        std::cout << "Core SHA256: " << game.coreSha256 << '\n';
    }

    return inventory.deviceId.empty() ? 1 : 0;
}
