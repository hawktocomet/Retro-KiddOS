// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <array>
#include <sstream>
#include <string>
#include <string_view>

namespace KiddosGames {

// RetroArch 1.20's native shortcut actions. Keep this list synchronized with
// the target-supported config keys and test every inherited button binding.
inline constexpr std::array<std::string_view, 41> kNativeHotkeyActions = {
    "ai_service", "audio_mute", "cheat_index_minus", "cheat_index_plus",
    "cheat_toggle", "close_content", "desktop_menu_toggle",
    "disk_eject_toggle", "disk_next", "disk_prev", "enable_hotkey",
    "exit_emulator", "fps_toggle", "frame_advance", "game_focus_toggle",
    "grab_mouse_toggle", "hold_fast_forward", "hold_slowmotion",
    "load_state", "menu_toggle", "movie_record_toggle",
    "netplay_game_watch", "netplay_host_toggle", "osk_toggle",
    "pause_toggle", "recording_toggle", "reset", "rewind", "save_state",
    "screenshot", "send_debug_info", "shader_next", "shader_prev",
    "state_slot_decrease", "state_slot_increase", "streaming_toggle",
    "toggle_fast_forward", "toggle_fullscreen", "toggle_slowmotion",
    "volume_down", "volume_up"
};

inline bool isNativeHotkeyConfigKey(std::string_view key) {
    if (key == "input_menu_toggle_gamepad_combo") return true;
    constexpr std::array<std::string_view, 4> suffixes = {
        "", "_axis", "_btn", "_mbtn"
    };
    for (const auto action : kNativeHotkeyActions) {
        for (const auto suffix : suffixes) {
            std::string candidate = "input_";
            candidate.append(action);
            candidate.append(suffix);
            if (key == candidate) return true;
        }
    }
    return false;
}

inline std::string disabledNativeHotkeyConfig() {
    std::ostringstream output;
    constexpr std::array<std::string_view, 4> suffixes = {
        "", "_axis", "_btn", "_mbtn"
    };
    for (const auto action : kNativeHotkeyActions) {
        for (const auto suffix : suffixes)
            output << "input_" << action << suffix << " = \"nul\"\n";
    }
    output << "input_menu_toggle_gamepad_combo = \"0\"\n";
    return output.str();
}

inline std::string withoutNativeGameplayShortcuts(
    const std::string& profile) {
    std::istringstream input(profile);
    std::ostringstream output;
    std::string line;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) {
            output << line << '\n';
            continue;
        }
        auto key = line.substr(0, equal);
        const auto first = key.find_first_not_of(" \t");
        const auto last = key.find_last_not_of(" \t");
        if (first == std::string::npos) {
            output << line << '\n';
            continue;
        }
        key = key.substr(first, last - first + 1);
        if (isNativeHotkeyConfigKey(key)) continue;
        output << line << '\n';
    }
    output << disabledNativeHotkeyConfig();
    return output.str();
}

} // namespace KiddosGames
