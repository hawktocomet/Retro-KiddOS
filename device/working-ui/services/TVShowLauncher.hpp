// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"
#include "../input/HardwareControlChannel.hpp"

namespace KiddosServices {
bool launchTVShow(const TVShow& show, KiddosControl::HardwareControlChannel& controls);
} // namespace KiddosServices
