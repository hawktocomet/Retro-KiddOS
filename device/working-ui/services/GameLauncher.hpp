// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"
#include "../input/HardwareControlChannel.hpp"
#include "../input/SelectHoldMonitor.hpp"
#include "../ui/ThemePalette.hpp"

namespace KiddosServices {

bool launchGame(const Game& game,
                KiddosControl::HardwareControlChannel& controls,
                KiddosInput::SelectHoldMonitor& selectHold,
                const KiddosThemePalette& theme);

} // namespace KiddosServices
