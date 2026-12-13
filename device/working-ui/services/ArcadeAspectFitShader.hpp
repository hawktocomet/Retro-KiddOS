// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <string>

namespace KiddosGames {

// Write a small GLSL pass that uses RetroArch's OriginalAspect uniform to
// preserve the active core's reported game ratio within its fixed viewport.
// When effectPreset is non-empty, append its single GLSL pass after the fit
// pass so the selected Parent Mode effect remains active.
bool writeArcadeAspectFitShaderPreset(const std::string& outputDirectory,
                                      const std::string& effectPreset,
                                      std::string& outputPreset);

} // namespace KiddosGames
