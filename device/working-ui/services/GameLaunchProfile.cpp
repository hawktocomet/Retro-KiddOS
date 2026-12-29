// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameLaunchProfile.hpp"
#include "RetroArchHotkeyPolicy.hpp"

#include <array>
#include <iomanip>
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

bool isManagedKey(const std::string& line, bool manageCoreOptionMode,
                  bool manageViewportBias) {
    static constexpr std::array<std::string_view, 36> keys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load",
        "stdin_cmd_enable", "input_exit_emulator",
        "input_exit_emulator_axis", "input_exit_emulator_btn",
        "input_exit_emulator_mbtn", "input_pause_toggle_axis",
        "input_pause_toggle_btn", "input_pause_toggle_mbtn",
        "input_enable_hotkey_btn",
        "joypad_autoconfig_dir", "core_options_path",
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
    if (isNativeHotkeyConfigKey(key)) return true;
    if (manageViewportBias &&
        (key == "video_viewport_bias_x" ||
         key == "video_viewport_bias_y"))
        return true;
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

bool blockSramOverwriteForGame(const std::string& platform,
                               const std::filesystem::path& rom) {
    if (platform != "snes") return true;

    // Kirby's Dream Land 3 (SA-1) needs cartridge RAM restored along with
    // its state. Retaining live SRAM can leave audio running with no image.
    // Match the verified title, permitting ordinary region/revision suffixes.
    std::string title = rom.stem().string();
    const auto suffix = title.find_first_of("([");
    if (suffix != std::string::npos) title.erase(suffix);
    title = trim(title);
    for (auto& c : title)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return title != "kirby's dream land 3" &&
           title != "kirbys dream land 3" &&
           title != "kirby’s dream land 3";
}

std::string buildRuntimeProfileConfig(
    const std::string& baseProfile,
    const ProgressLaunch& progress,
    const GameDisplayProfile* displayProfile,
    const std::string& coreOptionsPath,
    const std::string& overlayConfigPath,
    const std::string& joypadAutoconfigDir,
    const GameplayViewportResolution* viewport,
    bool blockSramOverwrite) {
    const GameDisplayProfile display = displayProfile
        ? *displayProfile : GameDisplayProfile{};
    const bool resolvedViewport = viewport &&
        viewport->viewport.x >= 0 && viewport->viewport.y >= 0 &&
        viewport->viewport.width > 0 && viewport->viewport.height > 0 &&
        viewport->viewport.x <= 720 - viewport->viewport.width &&
        viewport->viewport.y <= 720 - viewport->viewport.height;
    const GameViewport fallbackViewport{0, 0, 720, 720};
    const auto& activeViewport = resolvedViewport
        ? viewport->viewport : fallbackViewport;
    const bool preserveAspectRatio = resolvedViewport &&
        viewport->preserveAspectRatio;
    const bool coreProvidedAspectRatio = resolvedViewport &&
        viewport->coreProvidedAspectRatio && preserveAspectRatio;
    std::istringstream input(baseProfile);
    std::ostringstream output;
    std::string line;
    while (std::getline(input, line)) {
        if (!isManagedKey(line, !coreOptionsPath.empty(),
                          resolvedViewport))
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
           << "block_sram_overwrite = \""
           << (blockSramOverwrite ? "true" : "false") << "\"\n";
    output << "stdin_cmd_enable = \"true\"\n";
    output << disabledNativeHotkeyConfig()
           << "joypad_autoconfig_dir = \""
           << escapeConfig(joypadAutoconfigDir) << "\"\n";

    std::string viewportAspectRatio;
    if (coreProvidedAspectRatio) {
        // Core Provided (index 22 on the installed RetroArch 1.20) reads the
        // ratio reported by the loaded libretro core. The numeric Config
        // ratio is ignored in this mode, but keep a valid value in the file.
        viewportAspectRatio = "1.000000";
    } else if (preserveAspectRatio) {
        // The shared resolver gives both launch and preview the exact final
        // viewport. Its ratio preserves the selected platform's proportions.
        std::ostringstream ratio;
        ratio << std::fixed << std::setprecision(6)
              << static_cast<double>(activeViewport.width) /
                     activeViewport.height;
        viewportAspectRatio = ratio.str();
    }
    output << "core_options_path = \""
           << escapeConfig(coreOptionsPath) << "\"\n"
           << "input_overlay_enable = \""
           << (overlayConfigPath.empty() ? "false" : "true") << "\"\n"
           << "input_overlay = \""
           << escapeConfig(overlayConfigPath) << "\"\n"
           << "input_overlay_auto_scale = \"false\"\n"
           << "input_overlay_opacity = \"1.0\"\n"
           << "input_overlay_scale = \"1.0\"\n"
           << "input_overlay_hide_in_menu = \"true\"\n"
           << "input_overlay_show_inputs = \"false\"\n"
           << "video_shader_enable = \""
           << (display.effect == GameScreenEffect::Clean
                   ? "false" : "true")
           << "\"\n"
           << "video_scale_integer = \""
           << "false\"\n"
           << "video_force_aspect = \""
           << (preserveAspectRatio ? "true" : "false") << "\"\n"
           << "video_aspect_ratio_auto = \""
           << (coreProvidedAspectRatio ? "true" : "false") << "\"\n"
           << "video_aspect_ratio = \""
           << (preserveAspectRatio ? viewportAspectRatio : "1.000000")
           << "\"\n"
           << "aspect_ratio_index = \""
           << (coreProvidedAspectRatio ? "22" : "23") << "\"\n"
           << "custom_viewport_x = \""
           << activeViewport.x << "\"\n"
           << "custom_viewport_y = \""
           << activeViewport.y << "\"\n"
           << "custom_viewport_width = \""
           << activeViewport.width << "\"\n"
           << "custom_viewport_height = \""
           << activeViewport.height << "\"\n";
    if (resolvedViewport) {
        // Blue's RetroArch 1.20 GL driver needs a 1.0 viewport anchor to
        // render catalog-defined viewports at their exact physical position.
        const char* viewportBias = coreProvidedAspectRatio
            ? "0.500000" : "1.000000";
        output << "video_viewport_bias_x = \"" << viewportBias << "\"\n"
               << "video_viewport_bias_y = \"" << viewportBias << "\"\n";
    }
    if (!coreOptionsPath.empty())
        output << "global_core_options = \"true\"\n"
               << "game_specific_options = \"false\"\n";

    output << "cheat_database_path = \"/storage/.config/kiddos/disabled-cheats\"\n"
           << "apply_cheats_after_load = \"false\"\n";
    return output.str();
}

} // namespace KiddosGames
