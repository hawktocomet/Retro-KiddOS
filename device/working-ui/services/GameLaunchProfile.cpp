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

bool isManagedKey(const std::string& line, bool manageCoreOptionMode) {
    static constexpr std::array<std::string_view, 31> keys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load",
        "stdin_cmd_enable", "input_exit_emulator",
        "input_exit_emulator_axis", "input_exit_emulator_btn",
        "input_exit_emulator_mbtn", "core_options_path",
        "input_overlay_enable", "input_overlay",
        "input_overlay_auto_scale", "input_overlay_opacity",
        "input_overlay_scale", "input_overlay_hide_in_menu",
        "input_overlay_show_inputs", "video_shader_enable",
        "video_scale_integer", "video_force_aspect",
        "video_aspect_ratio_auto", "video_aspect_ratio",
        "aspect_ratio_index", "custom_viewport_x", "custom_viewport_y",
        "custom_viewport_width", "custom_viewport_height"
    };
    const auto equal = line.find('=');
    if (equal == std::string::npos) return false;
    const auto key = trim(line.substr(0, equal));
    if (manageCoreOptionMode &&
        (key == "global_core_options" || key == "game_specific_options"))
        return true;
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
    const AssistanceLaunch& assistance,
    const GameDisplayProfile* displayProfile,
    const std::string& coreOptionsPath,
    const std::string& overlayConfigPath) {
    const GameDisplayProfile display = displayProfile
        ? *displayProfile : GameDisplayProfile{};
    std::istringstream input(baseProfile);
    std::ostringstream output;
    std::string line;
    while (std::getline(input, line)) {
        if (!isManagedKey(line, !coreOptionsPath.empty()))
            output << line << '\n';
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
    output << "stdin_cmd_enable = \"true\"\n";
    output << "input_exit_emulator = \"nul\"\n"
           << "input_exit_emulator_axis = \"nul\"\n"
           << "input_exit_emulator_btn = \"nul\"\n"
           << "input_exit_emulator_mbtn = \"nul\"\n";

    const bool aspectCorrected = display.bezelEnabled ||
        display.screenSize != GameScreenSize::FillSquare;
    const bool integerScale =
        display.screenSize == GameScreenSize::IntegerScaling;
    const bool fillSquare = !display.bezelEnabled &&
        display.screenSize == GameScreenSize::FillSquare;
    output << "core_options_path = \""
           << escapeConfig(coreOptionsPath) << "\"\n"
           << "input_overlay_enable = \""
           << (display.bezelEnabled ? "true" : "false") << "\"\n"
           << "input_overlay = \""
           << escapeConfig(overlayConfigPath) << "\"\n"
           << "input_overlay_auto_scale = \"true\"\n"
           << "input_overlay_opacity = \"1.0\"\n"
           << "input_overlay_scale = \"1.0\"\n"
           << "input_overlay_hide_in_menu = \"true\"\n"
           << "input_overlay_show_inputs = \"false\"\n"
           << "video_shader_enable = \""
           << (display.effect == GameScreenEffect::Clean ? "false" : "true")
           << "\"\n"
           << "video_scale_integer = \""
           << (integerScale ? "true" : "false") << "\"\n"
           << "video_force_aspect = \""
           << (aspectCorrected ? "true" : "false") << "\"\n"
           << "video_aspect_ratio_auto = \""
           << (aspectCorrected ? "true" : "false") << "\"\n"
           << "video_aspect_ratio = \""
           << (fillSquare ? "1.000000" : "-1.000000") << "\"\n"
           << "aspect_ratio_index = \""
           << (fillSquare ? "23" : "0") << "\"\n"
           << "custom_viewport_x = \"0\"\n"
           << "custom_viewport_y = \"0\"\n"
           << "custom_viewport_width = \""
           << (fillSquare ? "720" : "0") << "\"\n"
           << "custom_viewport_height = \""
           << (fillSquare ? "720" : "0") << "\"\n";
    if (!coreOptionsPath.empty())
        output << "global_core_options = \"true\"\n"
               << "game_specific_options = \"false\"\n";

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
