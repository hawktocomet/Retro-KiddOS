// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerInventory.hpp"

#include <array>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace KiddosMultiplayer {
namespace {

std::string shellQuote(const std::string& value) {
    std::string result = "'";
    for (char c : value) {
        if (c == '\'') {
            result += "'\\''";
        } else {
            result += c;
        }
    }
    result += "'";
    return result;
}

std::string sha256File(const std::string& path) {
    const std::string command =
        "sha256sum -- " + shellQuote(path) + " 2>/dev/null";

    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return {};
    }

    std::array<char, 256> output{};
    const char* line = fgets(output.data(), output.size(), pipe);
    const int status = pclose(pipe);

    if (!line || status != 0) {
        return {};
    }

    const std::string result(output.data());
    if (result.size() < 64) {
        return {};
    }

    return result.substr(0, 64);
}

std::string localHostname() {
    std::array<char, 256> hostname{};
    if (gethostname(hostname.data(), hostname.size() - 1) != 0) {
        throw std::runtime_error("Unable to determine device hostname");
    }
    return hostname.data();
}

} // namespace

DeviceInventory scanInventory(
    const std::string& deviceId,
    const std::vector<GameDefinition>& definitions) {

    DeviceInventory inventory;
    inventory.deviceId = deviceId;

    for (const auto& definition : definitions) {
        if (!std::filesystem::is_regular_file(definition.romPath) ||
            !std::filesystem::is_regular_file(definition.corePath)) {
            continue;
        }

        const std::string romHash = sha256File(definition.romPath);
        const std::string coreHash = sha256File(definition.corePath);

        if (romHash.empty() || coreHash.empty()) {
            continue;
        }

        inventory.games.push_back({
            definition.id,
            romHash,
            coreHash
        });
    }

    return inventory;
}

DeviceInventory scanLocalInventory() {
    return scanInventory(localHostname(), catalog());
}

} // namespace KiddosMultiplayer
