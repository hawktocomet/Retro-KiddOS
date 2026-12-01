// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "MultiplayerCatalog.hpp"

#include <functional>

namespace KiddosMultiplayer {

bool launchGame(const GameDefinition& game, bool host,
                const std::function<void()>& onHostReady = {});

} // namespace KiddosMultiplayer
