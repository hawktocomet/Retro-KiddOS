// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "RetroArchHotkeyPolicy.hpp"

#include <string>

namespace KiddosGames {

inline std::string withoutKiddosGameplayConflicts(
    const std::string& profile) {
    // Retain normal gameplay mappings and neutralize every native frontend
    // shortcut inherited from the installed controller autoconfiguration.
    return withoutNativeGameplayShortcuts(profile);
}

} // namespace KiddosGames
