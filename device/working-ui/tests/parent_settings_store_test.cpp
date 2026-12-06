// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/GameVisualStyleStore.hpp"
#include "../services/ThemeSettingsStore.hpp"
#include "../services/WifiPowerPreferenceStore.hpp"
#include "../ui/ThemePalette.hpp"

#include <cmath>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unistd.h>

namespace fs = std::filesystem;

double luminance(SDL_Color color) {
    const auto channel = [](int value) {
        const double normalized = value / 255.0;
        return normalized <= 0.04045 ? normalized / 12.92
            : std::pow((normalized + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.r) + 0.7152 * channel(color.g) +
           0.0722 * channel(color.b);
}

bool readable(SDL_Color foreground, SDL_Color background) {
    const double a = luminance(foreground);
    const double b = luminance(background);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05) >= 4.5;
}

int main() {
    char temporary[] = "/tmp/kiddos-parent-settings-XXXXXX";
    char* directory = mkdtemp(temporary);
    if (!directory) return 1;
    const fs::path root(directory);

    bool enabled = true;
    bool configured = true;
    WifiPowerPreferenceStore wifi(root / "missing/wifi-enabled.conf");
    if (!wifi.load(enabled, configured) || configured) return 2;
    WifiPowerPreferenceStore wifiSaved(root / "wifi-enabled.conf");
    if (!wifiSaved.save(false) || !wifiSaved.load(enabled, configured) ||
        !configured || enabled) return 3;
    {
        std::ofstream invalid(root / "wifi-enabled.conf", std::ios::trunc);
        invalid << "wifi-enabled=0\nwifi-enabled=1\n";
    }
    if (wifiSaved.load(enabled, configured)) return 4;

    ThemeSettingsStore themes(root / "theme.conf");
    int theme = -1;
    if (!themes.loadOrDefault(theme) || theme != 0 || !themes.save(7) ||
        !themes.load(theme) || theme != 7 || themes.save(8)) return 5;
    {
        std::ofstream invalid(root / "theme.conf", std::ios::trunc);
        invalid << "version=1\ntheme=Blue\ntheme=Red\n";
    }
    if (themes.load(theme)) return 6;

    KiddosGames::GameVisualStyleStore styles(root / "styles.conf");
    KiddosGames::VisualStyle style = KiddosGames::VisualStyle::Original;
    if (!styles.overrideForGame("gb/Tetris.gb", style) ||
        style != KiddosGames::VisualStyle::UseSystemDefault ||
        KiddosGames::GameVisualStyleStore::systemDefaultFor("gb") !=
            KiddosGames::VisualStyle::Original ||
        !styles.setOverrideForGame("gb/Tetris.gb",
            KiddosGames::VisualStyle::Original) ||
        !styles.overrideForGame("gb/Tetris.gb", style) ||
        style != KiddosGames::VisualStyle::Original ||
        !styles.setOverrideForGame("gb/Tetris.gb",
            KiddosGames::VisualStyle::UseSystemDefault) ||
        !styles.overrideForGame("gb/Tetris.gb", style) ||
        style != KiddosGames::VisualStyle::UseSystemDefault ||
        styles.setOverrideForGame("../outside.gb",
            KiddosGames::VisualStyle::Original)) return 7;
    std::ifstream styleInput(root / "styles.conf");
    const std::string serializedStyles{
        std::istreambuf_iterator<char>(styleInput),
        std::istreambuf_iterator<char>()};
    const std::array<const char*, 9> systems = {
        "gb", "gbc", "gba", "nes", "snes", "genesis", "ngp",
        "ngpc", "arcade"
    };
    for (const char* system : systems) {
        const std::string setting = std::string("system \"") + system +
                                    "\" \"original\"";
        if (serializedStyles.find(setting) == std::string::npos) return 10;
    }

    const KiddosThemePalette blue = kiddosThemePalette(0);
    if (blue.background.r != 12 || blue.background.g != 18 ||
        blue.background.b != 42 || blue.accent.r != 80 ||
        blue.accent.g != 190 || blue.accent.b != 255) return 8;
    for (int index = 0; index < 8; ++index) {
        const auto palette = kiddosThemePalette(index);
        if (!readable(palette.text, palette.background) ||
            !readable(palette.text, palette.panel) ||
            !readable(palette.text, palette.selection)) return 9;
    }

    fs::remove_all(root);
    std::cout << "PASS: Wi-Fi preference, theme, style, and palette contracts\n";
    return 0;
}
