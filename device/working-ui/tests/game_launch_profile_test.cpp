// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameLaunchProfile.hpp"
#include "../services/RetroArchJoypadAutoconfig.hpp"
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

static void assertNativeShortcutsDisabled(const std::string& profile) {
    constexpr const char* suffixes[] = {"", "_axis", "_btn", "_mbtn"};
    for (const auto action : KiddosGames::kNativeHotkeyActions) {
        for (const auto* suffix : suffixes) {
            const std::string key = "input_" + std::string(action) + suffix;
            assert(countKey(profile, key) == 1);
            assert(hasLine(profile, key + " = \"nul\""));
        }
    }
    assert(countKey(profile, "input_menu_toggle_gamepad_combo") == 1);
    assert(hasLine(profile, "input_menu_toggle_gamepad_combo = \"0\""));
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

    const std::string baseWithInheritedShortcuts = base +
        "input_enable_hotkey_btn = \"12\"\n"
        "input_menu_toggle_btn = \"2\"\n"
        "input_menu_toggle_gamepad_combo = \"2\"\n"
        "input_pause_toggle_btn = \"1\"\n"
        "input_save_state_btn = \"5\"\n"
        "input_x_btn = \"2\"\n";
    const auto active = KiddosGames::buildRuntimeProfileConfig(
        baseWithInheritedShortcuts, resume, assistance);
    assertNativeShortcutsDisabled(active);
    assert(hasLine(active, "input_x_btn = \"2\""));
    const std::vector<std::string> managedKeys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load",
        "stdin_cmd_enable", "input_exit_emulator",
        "input_exit_emulator_axis", "input_exit_emulator_btn",
        "input_exit_emulator_mbtn", "input_pause_toggle_axis",
        "input_pause_toggle_btn", "input_pause_toggle_mbtn",
        "input_enable_hotkey_btn",
        "joypad_autoconfig_dir"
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
    assert(hasLine(active, "input_pause_toggle_axis = \"nul\""));
    assert(hasLine(active, "input_pause_toggle_btn = \"nul\""));
    assert(hasLine(active, "input_pause_toggle_mbtn = \"nul\""));
    assert(hasLine(active, "input_enable_hotkey_btn = \"nul\""));
    assert(hasLine(active, "joypad_autoconfig_dir = \"/storage/joypads\""));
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
    display.screenScaling = KiddosDisplay::Scaling::Fit;
    display.gameBoyPalette = KiddosGames::GameBoyPalette::ClassicGreen;
    KiddosGames::GameplayViewportResolution gbBezelViewport;
    assert(KiddosGames::resolveGameplayViewport(
        "gb", display, gbBezelViewport));
    const auto displayConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, assistance, &display, "/tmp/gambatte profile.opt",
        "/tmp/overlay profile.cfg", "/storage/joypads",
        &gbBezelViewport);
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
        "input_overlay_auto_scale = \"false\""));
    assert(hasLine(displayConfig, "video_scale_integer = \"false\""));
    assert(hasLine(displayConfig,
        "video_shader_enable = \"true\""));
    assert(hasLine(displayConfig,
        "video_force_aspect = \"true\""));
    assert(hasLine(displayConfig,
        "video_aspect_ratio = \"1.111111\""));
    assert(hasLine(displayConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(displayConfig, "custom_viewport_y = \"36\""));
    assert(hasLine(displayConfig, "custom_viewport_width = \"720\""));
    assert(hasLine(displayConfig, "custom_viewport_height = \"648\""));
    assert(hasLine(displayConfig,
        "global_core_options = \"true\""));
    assert(hasLine(displayConfig,
        "game_specific_options = \"false\""));

    KiddosGames::AssistanceLaunch disabled;
    display.bezelEnabled = false;
    display.effect = KiddosGames::GameScreenEffect::Clean;
    display.screenScaling = KiddosDisplay::Scaling::Fit;
    KiddosGames::GameplayViewportResolution aspectViewport;
    assert(KiddosGames::resolveGameplayViewport(
        "gb", display, aspectViewport));
    assert(aspectViewport.viewport.x == 0 &&
           aspectViewport.viewport.y == 36 &&
           aspectViewport.viewport.width == 720 &&
           aspectViewport.viewport.height == 648 &&
           aspectViewport.preserveAspectRatio &&
           !aspectViewport.bezelApplied);
    const auto aspectConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, disabled, &display, {}, {}, "/storage/joypads",
        &aspectViewport);
    assert(hasLine(aspectConfig, "video_force_aspect = \"true\""));
    assert(hasLine(aspectConfig, "video_aspect_ratio = \"1.111111\""));
    assert(hasLine(aspectConfig, "custom_viewport_y = \"36\""));
    assert(hasLine(aspectConfig, "custom_viewport_height = \"648\""));

    display.screenScaling = KiddosDisplay::Scaling::Stretch;
    KiddosGames::GameplayViewportResolution fullScreenViewport;
    assert(KiddosGames::resolveGameplayViewport(
        "gb", display, fullScreenViewport));
    const auto fillConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, disabled, &display, {}, {}, "/storage/joypads",
        &fullScreenViewport);
    assert(hasLine(fillConfig, "input_overlay_enable = \"false\""));
    assert(hasLine(fillConfig, "video_shader_enable = \"false\""));
    assert(hasLine(fillConfig, "video_force_aspect = \"false\""));
    assert(hasLine(fillConfig, "video_aspect_ratio = \"1.000000\""));
    assert(hasLine(fillConfig, "custom_viewport_width = \"720\""));
    assert(hasLine(fillConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(fillConfig, "custom_viewport_y = \"0\""));
    assert(hasLine(fillConfig, "custom_viewport_height = \"720\""));
    assert(hasLine(fillConfig, "video_viewport_bias_x = \"1.000000\""));
    assert(hasLine(fillConfig, "video_viewport_bias_y = \"1.000000\""));

    // Bezel mode overrides Stretch geometry without altering the saved
    // scaling preference in the profile model.
    display.bezelEnabled = true;
    KiddosGames::GameplayViewportResolution snesBezelViewport;
    assert(KiddosGames::resolveGameplayViewport(
        "snes", display, snesBezelViewport));
    const auto bezelFillConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, disabled, &display, {}, "/tmp/bezel-hold-overlay.cfg",
        "/storage/joypads", &snesBezelViewport);
    assert(hasLine(bezelFillConfig, "input_overlay_enable = \"true\""));
    assert(hasLine(bezelFillConfig,
        "input_overlay_auto_scale = \"false\""));
    assert(hasLine(bezelFillConfig, "video_scale_integer = \"false\""));
    assert(hasLine(bezelFillConfig, "video_force_aspect = \"true\""));
    assert(hasLine(bezelFillConfig, "video_aspect_ratio_auto = \"false\""));
    assert(hasLine(bezelFillConfig, "video_aspect_ratio = \"1.333333\""));
    assert(hasLine(bezelFillConfig, "aspect_ratio_index = \"23\""));
    assert(hasLine(bezelFillConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(bezelFillConfig, "custom_viewport_y = \"90\""));
    assert(hasLine(bezelFillConfig, "custom_viewport_width = \"720\""));
    assert(hasLine(bezelFillConfig, "custom_viewport_height = \"540\""));

    display.effect = KiddosGames::GameScreenEffect::Clean;
    display.screenScaling = KiddosDisplay::Scaling::Fit;
    KiddosGames::GameplayViewportResolution arcadeBezelFit;
    assert(KiddosGames::resolveGameplayViewport(
        "arcade", display, arcadeBezelFit));
    assert(arcadeBezelFit.aspectFitShader);
    const auto arcadeBezelFitConfig =
        KiddosGames::buildRuntimeProfileConfig(
            base, resume, disabled, &display, {},
            "/tmp/arcade-bezel-fit.cfg", "/tmp/kiddos-joypads",
            &arcadeBezelFit);
    assert(hasLine(arcadeBezelFitConfig,
        "video_shader_enable = \"true\""));
    assert(hasLine(arcadeBezelFitConfig,
        "video_force_aspect = \"true\""));
    assert(hasLine(arcadeBezelFitConfig,
        "video_aspect_ratio = \"1.333333\""));
    assert(hasLine(arcadeBezelFitConfig,
        "custom_viewport_y = \"90\""));
    assert(hasLine(arcadeBezelFitConfig,
        "custom_viewport_height = \"540\""));

    const std::string baseWithCustomBias = base +
        "video_viewport_bias_x = \"0.250000\"\n"
        "video_viewport_bias_y = \"0.500000\"\n";
    const auto gbViewportConfig = KiddosGames::buildRuntimeProfileConfig(
        baseWithCustomBias, resume, disabled, &display, {},
        "/tmp/gb-bezel-overlay.cfg",
        "/tmp/kiddos-joypads", &gbBezelViewport);
    assert(hasLine(gbViewportConfig, "video_scale_integer = \"false\""));
    assert(hasLine(gbViewportConfig, "video_force_aspect = \"true\""));
    assert(hasLine(gbViewportConfig,
        "video_aspect_ratio_auto = \"false\""));
    assert(hasLine(gbViewportConfig, "aspect_ratio_index = \"23\""));
    assert(hasLine(gbViewportConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(gbViewportConfig, "custom_viewport_y = \"36\""));
    assert(hasLine(gbViewportConfig, "custom_viewport_width = \"720\""));
    assert(hasLine(gbViewportConfig, "custom_viewport_height = \"648\""));
    assert(hasLine(gbViewportConfig,
        "video_aspect_ratio = \"1.111111\""));
    assert(countKey(gbViewportConfig, "video_viewport_bias_x") == 1);
    assert(countKey(gbViewportConfig, "video_viewport_bias_y") == 1);
    assert(hasLine(gbViewportConfig,
        "video_viewport_bias_x = \"1.000000\""));
    assert(hasLine(gbViewportConfig,
        "video_viewport_bias_y = \"1.000000\""));
    display.bezelEnabled = true;
    KiddosGames::GameplayViewportResolution arcadeBezel;
    assert(KiddosGames::resolveGameplayViewport(
        "arcade", display, arcadeBezel));
    const auto arcadeBezelConfig =
        KiddosGames::buildRuntimeProfileConfig(
            base, resume, disabled, &display, {},
            "/tmp/arcade-bezel.cfg", "/tmp/kiddos-joypads",
            &arcadeBezel);
    assert(hasLine(arcadeBezelConfig,
        "aspect_ratio_index = \"23\""));
    assert(hasLine(arcadeBezelConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(arcadeBezelConfig, "custom_viewport_y = \"90\""));
    assert(hasLine(arcadeBezelConfig,
        "custom_viewport_width = \"720\""));
    assert(hasLine(arcadeBezelConfig,
        "custom_viewport_height = \"540\""));
    assert(hasLine(arcadeBezelConfig,
        "video_aspect_ratio = \"1.333333\""));
    display.bezelEnabled = false;
    display.screenScaling = KiddosDisplay::Scaling::Fit;
    KiddosGames::GameplayViewportResolution arcadeFit;
    assert(KiddosGames::resolveGameplayViewport(
        "arcade", display, arcadeFit));
    assert(arcadeFit.coreProvidedAspectRatio &&
           arcadeFit.viewport.x == 0 && arcadeFit.viewport.y == 0 &&
           arcadeFit.viewport.width == 720 &&
           arcadeFit.viewport.height == 720);
    const auto arcadeFitConfig = KiddosGames::buildRuntimeProfileConfig(
        base, resume, disabled, &display, {},
        "/tmp/arcade-fit.cfg", "/tmp/kiddos-joypads", &arcadeFit);
    assert(hasLine(arcadeFitConfig, "video_force_aspect = \"true\""));
    assert(hasLine(arcadeFitConfig,
        "video_aspect_ratio_auto = \"true\""));
    assert(hasLine(arcadeFitConfig,
        "aspect_ratio_index = \"22\""));
    assert(hasLine(arcadeFitConfig,
        "video_viewport_bias_x = \"0.500000\""));
    assert(hasLine(arcadeFitConfig,
        "video_viewport_bias_y = \"0.500000\""));
    assert(hasLine(arcadeFitConfig, "custom_viewport_x = \"0\""));
    assert(hasLine(arcadeFitConfig, "custom_viewport_y = \"0\""));
    assert(hasLine(arcadeFitConfig,
        "custom_viewport_width = \"720\""));
    assert(hasLine(arcadeFitConfig,
        "custom_viewport_height = \"720\""));
    assert(countKey(fillConfig, "global_core_options") == 0);
    display.bezelEnabled = false;
    const auto preservedViewportBias =
        KiddosGames::buildRuntimeProfileConfig(
            baseWithCustomBias, resume, disabled, &display);
    assert(countKey(preservedViewportBias, "video_viewport_bias_x") == 1);
    assert(countKey(preservedViewportBias, "video_viewport_bias_y") == 1);
    assert(hasLine(preservedViewportBias,
        "video_viewport_bias_x = \"0.250000\""));
    assert(hasLine(preservedViewportBias,
        "video_viewport_bias_y = \"0.500000\""));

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
    assert(hasLine(inactive, "input_enable_hotkey_btn = \"nul\""));
    assert(hasLine(inactive,
        "cheat_database_path = \"/storage/.config/kiddos/disabled-cheats\""));
    assert(hasLine(inactive, "apply_cheats_after_load = \"false\""));

    const std::string controller =
        "input_a_btn = \"1\"\n"
        "input_b_btn = \"0\"\n"
        "input_x_btn = \"2\"\n"
        "input_y_btn = \"3\"\n"
        "input_select_btn = \"12\"\n"
        "input_start_btn = \"13\"\n"
        "input_enable_hotkey_btn = \"12\"\n"
        "input_menu_toggle_btn = \"2\"\n"
        "input_menu_toggle_gamepad_combo = \"2\"\n"
        "input_exit_emulator_btn = \"13\"\n"
        "input_pause_toggle_axis = \"+0\"\n"
        "input_pause_toggle_btn = \"1\"\n"
        "input_pause_toggle_mbtn = \"1\"\n"
        "input_save_state_btn = \"5\"\n"
        "input_load_state_btn = \"4\"\n"
        "input_rewind_btn = \"6\"\n"
        "input_state_slot_increase_btn = \"8\"\n"
        "input_state_slot_decrease_btn = \"9\"\n";
    const auto safeController =
        KiddosGames::withoutKiddosGameplayConflicts(controller);
    assert(hasLine(safeController, "input_a_btn = \"1\""));
    assert(hasLine(safeController, "input_b_btn = \"0\""));
    assert(hasLine(safeController, "input_x_btn = \"2\""));
    assert(hasLine(safeController, "input_y_btn = \"3\""));
    assert(hasLine(safeController, "input_select_btn = \"12\""));
    assert(hasLine(safeController, "input_start_btn = \"13\""));
    assert(hasLine(safeController, "input_enable_hotkey_btn = \"nul\""));
    assert(hasLine(safeController, "input_exit_emulator_btn = \"nul\""));
    assert(hasLine(safeController, "input_pause_toggle_axis = \"nul\""));
    assert(hasLine(safeController, "input_pause_toggle_btn = \"nul\""));
    assert(hasLine(safeController, "input_pause_toggle_mbtn = \"nul\""));
    assert(countKey(safeController, "input_a_btn") == 1);
    assertNativeShortcutsDisabled(safeController);
    const auto safeControllerWithoutHotkey =
        KiddosGames::withoutKiddosGameplayConflicts(
            "input_select_btn = \"12\"\ninput_start_btn = \"13\"\n");
    assert(hasLine(safeControllerWithoutHotkey,
        "input_enable_hotkey_btn = \"nul\""));
    assert(hasLine(safeControllerWithoutHotkey,
        "input_exit_emulator_btn = \"nul\""));
    assert(hasLine(safeControllerWithoutHotkey, "input_select_btn = \"12\""));
    assert(hasLine(safeControllerWithoutHotkey, "input_start_btn = \"13\""));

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
