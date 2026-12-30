// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../models/Models.hpp"
#include "LibraryData.hpp"

#include <vector>

namespace KiddosServices {

bool loadGameSlots();
bool loadGameSlots(const std::vector<KiddosLibrary::Item>& items);
const std::vector<Game>& games();

} // namespace KiddosServices
