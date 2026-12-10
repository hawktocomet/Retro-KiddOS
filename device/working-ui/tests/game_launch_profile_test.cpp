// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameLaunchProfile.hpp"
#include "../services/RetroArchLaunchArguments.hpp"

#include <cassert>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

static std::string readFile(const std::string& path) {
    std::ifstream input(path);
    assert(input);
    return std::string((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
}

static int countKey(const std::string& profile, const std::string& key) {
    std::istringstream input(profile);
    std::string line;
    int count = 0;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        if (line.substr(0, equal).find_first_not_of(" \t") ==
            std::string::npos)
            continue;
        const auto start = line.find_first_not_of(" \t");
        const auto end = line.find_last_not_of(" \t", equal - 1);
        if (line.substr(start, end - start + 1) == key) ++count;
    }
    return count;
}

static bool hasLine(const std::string& profile, const std::string& line) {
    std::istringstream input(profile);
    std::string candidate;
    while (std::getline(input, candidate))
        if (candidate == line) return true;
    return false;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string base = readFile(argv[1]);
    KiddosGames::ProgressLaunch resume;
    resume.autoLoad = true;
    resume.autoSave = true;
    resume.savestateDirectory = "/tmp/game states";
    resume.sortSavestates = true;
    KiddosGames::AssistanceLaunch assistance;
    assistance.compatible = true;
    assistance.applyAfterLoad = true;
    assistance.databasePath = "/tmp/game assistance";

    const auto active = KiddosGames::buildRuntimeProfileConfig(
        base, resume, assistance);
    const std::vector<std::string> managedKeys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load",
        "stdin_cmd_enable", "input_exit_emulator",
        "input_exit_emulator_axis", "input_exit_emulator_btn",
        "input_exit_emulator_mbtn"
    };
    for (const auto& key : managedKeys)
        assert(countKey(active, key) == 1);
    assert(hasLine(active, "savestate_auto_load = \"true\""));
    assert(hasLine(active, "savestate_auto_save = \"true\""));
    assert(hasLine(active, "savestate_directory = \"/tmp/game states\""));
    assert(hasLine(active, "sort_savestates_enable = \"true\""));
    assert(hasLine(active, "savestate_auto_index = \"false\""));
    assert(hasLine(active, "stdin_cmd_enable = \"true\""));
    assert(hasLine(active, "input_exit_emulator = \"nul\""));
    assert(hasLine(active, "input_exit_emulator_axis = \"nul\""));
    assert(hasLine(active, "input_exit_emulator_btn = \"nul\""));
    assert(hasLine(active, "input_exit_emulator_mbtn = \"nul\""));
    assert(hasLine(active,
        "cheat_database_path = \"/tmp/game assistance\""));
    assert(hasLine(active, "apply_cheats_after_load = \"true\""));
    assert(active.find("/storage/.config/kiddos/disabled-cheats") ==
           std::string::npos);
    assert(hasLine(active, "input_menu_toggle = \"nul\""));
    assert(hasLine(active, "video_fullscreen_y = \"720\""));

    KiddosGames::GameDisplayProfile display;
    display.bezelEnabled = true;
    display.effect = KiddosGames::GameScreenEffect::Scanlines;
    display.screenSize = KiddosGames::GameScreenSize::MaximumFit;
    display.gameBoyPalette = KiddosGames::GameBoyPalette::ClassicGreen;
    const auto displayConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, assistance, &display, "/tmp/gambatte profile.opt",
        "/tmp/overlay profile.cfg");
    const std::vector<std::string> displayKeys = {
        "core_options_path", "input_overlay_enable", "input_overlay",
        "input_overlay_auto_scale", "input_overlay_opacity",
        "input_overlay_scale", "input_overlay_hide_in_menu",
        "input_overlay_show_inputs", "video_shader_enable",
        "video_scale_integer", "video_force_aspect",
        "video_aspect_ratio_auto", "video_aspect_ratio",
        "aspect_ratio_index", "custom_viewport_x", "custom_viewport_y",
        "custom_viewport_width", "custom_viewport_height",
        "global_core_options", "game_specific_options"
    };
    for (const auto& key : displayKeys)
        assert(countKey(displayConfig, key) == 1);
    assert(hasLine(displayConfig,
        "input_overlay_enable = \"true\""));
    assert(hasLine(displayConfig,
        "input_overlay = \"/tmp/overlay profile.cfg\""));
    assert(hasLine(displayConfig,
        "video_shader_enable = \"true\""));
    assert(hasLine(displayConfig,
        "video_force_aspect = \"true\""));
    assert(hasLine(displayConfig,
        "video_aspect_ratio = \"-1.000000\""));
    assert(hasLine(displayConfig,
        "global_core_options = \"true\""));
    assert(hasLine(displayConfig,
        "game_specific_options = \"false\""));

    KiddosGames::AssistanceLaunch disabled;
    display.bezelEnabled = false;
    display.effect = KiddosGames::GameScreenEffect::Clean;
    display.screenSize = KiddosGames::GameScreenSize::FillSquare;
    const auto fillConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, disabled, &display);
    assert(hasLine(fillConfig, "input_overlay_enable = \"false\""));
    assert(hasLine(fillConfig, "video_shader_enable = \"false\""));
    assert(hasLine(fillConfig, "video_force_aspect = \"false\""));
    assert(hasLine(fillConfig, "video_aspect_ratio = \"1.000000\""));
    assert(hasLine(fillConfig, "custom_viewport_width = \"720\""));
    assert(countKey(fillConfig, "global_core_options") == 0);

    KiddosGames::ProgressLaunch fresh;
    fresh.autoLoad = false;
    fresh.autoSave = false;
    const auto inactive = KiddosGames::buildRuntimeProfileConfig(
        base, fresh, disabled);
    for (const auto& key : managedKeys)
        assert(countKey(inactive, key) == 1);
    assert(hasLine(inactive, "savestate_auto_load = \"false\""));
    assert(hasLine(inactive, "savestate_auto_save = \"false\""));
    assert(hasLine(inactive, "savestate_directory = \"\""));
    assert(hasLine(inactive, "sort_savestates_enable = \"false\""));
    assert(hasLine(inactive, "savestate_auto_index = \"false\""));
    assert(hasLine(inactive, "stdin_cmd_enable = \"true\""));
    assert(hasLine(inactive, "input_exit_emulator_btn = \"nul\""));
    assert(hasLine(inactive,
        "cheat_database_path = \"/storage/.config/kiddos/disabled-cheats\""));
    assert(hasLine(inactive, "apply_cheats_after_load = \"false\""));

    const auto cleanArguments = KiddosGames::buildRetroArchLaunchArguments(
        "/storage/retroarch.cfg", "/tmp/game profile.cfg", "",
        "/storage/cores/gambatte_libretro.so", "/storage/roms/Game.gb",
        false);
    const std::vector<std::string> expectedCleanArguments = {
        "retroarch", "--config", "/storage/retroarch.cfg",
        "--appendconfig", "/tmp/game profile.cfg", "-L",
        "/storage/cores/gambatte_libretro.so", "/storage/roms/Game.gb"
    };
    assert(cleanArguments == expectedCleanArguments);

    const auto shaderArguments = KiddosGames::buildRetroArchLaunchArguments(
        "/storage/retroarch.cfg", "/tmp/game profile.cfg",
        "/storage/.config/kiddos/retroarch/handheld-lcd.glslp",
        "/storage/cores/gambatte_libretro.so", "/storage/roms/Game.gb",
        true);
    const std::vector<std::string> expectedShaderArguments = {
        "retroarch", "--config", "/storage/retroarch.cfg",
        "--appendconfig", "/tmp/game profile.cfg", "--set-shader",
        "/storage/.config/kiddos/retroarch/handheld-lcd.glslp",
        "--verbose", "-L", "/storage/cores/gambatte_libretro.so",
        "/storage/roms/Game.gb"
    };
    assert(shaderArguments == expectedShaderArguments);
    return 0;
}
