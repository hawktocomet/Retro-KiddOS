// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <csignal>

namespace KiddosApp {

inline volatile std::sig_atomic_t terminationRequested = 0;

inline void recordTerminationSignal(int) {
    terminationRequested = 1;
}

} // namespace KiddosApp
