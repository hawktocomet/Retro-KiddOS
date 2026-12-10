// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"
#include "../input/HardwareControlChannel.hpp"
#include "../input/SelectHoldMonitor.hpp"

namespace KiddosServices {

bool launchMovie(const Movie& movie,
                 KiddosControl::HardwareControlChannel& controls,
                 KiddosInput::SelectHoldMonitor& selectHold);

} // namespace KiddosServices
