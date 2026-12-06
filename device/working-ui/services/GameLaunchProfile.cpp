// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameLaunchProfile.hpp"

#include <array>
#include <sstream>
#include <string_view>

namespace KiddosGames {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

bool isManagedKey(const std::string& line) {
    static constexpr std::array<std::string_view, 8> keys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load"
    };
    const auto equal = line.find('=');
    if (equal == std::string::npos) return false;
    const auto key = trim(line.substr(0, equal));
    for (const auto candidate : keys)
        if (key == candidate) return true;
    return false;
}

std::string escapeConfig(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (const char c : value) {
        if (c == '\\' || c == '"') escaped.push_back('\\');
        escaped.push_back(c);
    }
    return escaped;
}

} // namespace

std::string buildRuntimeProfileConfig(
    const std::string& baseProfile,
    const ProgressLaunch& progress,
    const AssistanceLaunch& assistance) {
    std::istringstream input(baseProfile);
    std::ostringstream output;
    std::string line;
    while (std::getline(input, line)) {
        if (!isManagedKey(line)) output << line << '\n';
    }

    output << "savestate_auto_load = \""
           << (progress.autoLoad ? "true" : "false") << "\"\n"
           << "savestate_auto_save = \""
           << (progress.autoSave ? "true" : "false") << "\"\n"
           << "savestate_directory = \""
           << escapeConfig(progress.savestateDirectory.string()) << "\"\n"
           << "sort_savestates_enable = \""
           << (progress.sortSavestates ? "true" : "false") << "\"\n"
           << "savestate_auto_index = \"false\"\n"
           << "block_sram_overwrite = \"true\"\n";

    if (assistance.compatible) {
        output << "cheat_database_path = \""
               << escapeConfig(assistance.databasePath.string()) << "\"\n"
               << "apply_cheats_after_load = \""
               << (assistance.applyAfterLoad ? "true" : "false")
               << "\"\n";
    } else {
        output << "cheat_database_path = \"/storage/.config/kiddos/disabled-cheats\"\n"
               << "apply_cheats_after_load = \"false\"\n";
    }
    return output.str();
}

} // namespace KiddosGames
