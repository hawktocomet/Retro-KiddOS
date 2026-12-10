// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>
#include <vector>

namespace KiddosGames {

inline std::vector<std::string> buildRetroArchLaunchArguments(
    const std::string& configPath, const std::string& runtimeProfilePath,
    const std::string& shaderPath, const std::string& corePath,
    const std::string& romPath, bool verbose) {
    std::vector<std::string> arguments = {
        "retroarch", "--config", configPath,
        "--appendconfig", runtimeProfilePath
    };
    if (!shaderPath.empty()) {
        arguments.emplace_back("--set-shader");
        arguments.push_back(shaderPath);
    }
    if (verbose) arguments.emplace_back("--verbose");
    arguments.emplace_back("-L");
    arguments.push_back(corePath);
    arguments.push_back(romPath);
    return arguments;
}

} // namespace KiddosGames
