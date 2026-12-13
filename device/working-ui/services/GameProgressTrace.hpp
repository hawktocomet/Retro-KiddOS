// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <unistd.h>

namespace KiddosGames::ProgressTrace {

inline constexpr const char* kMarkerPath =
    "/storage/.config/kiddos/diagnostics/game-progress";

inline bool enabled() noexcept {
    return ::access(kMarkerPath, R_OK) == 0;
}

} // namespace KiddosGames::ProgressTrace
