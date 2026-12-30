// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "LibraryData.hpp"

namespace KiddosServices {

// Discover and resolve every configured media category in one shared pass.
bool loadAllCatalogs();
bool loadAllCatalogs(const KiddosLibrary::CatalogItems& items);

} // namespace KiddosServices
