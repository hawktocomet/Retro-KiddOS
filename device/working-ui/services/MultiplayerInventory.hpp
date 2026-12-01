// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerCatalog.hpp"

#include <string>
#include <vector>

namespace KiddosMultiplayer {

DeviceInventory scanInventory(
    const std::string& deviceId,
    const std::vector<GameDefinition>& definitions);

DeviceInventory scanLocalInventory();

} // namespace KiddosMultiplayer
