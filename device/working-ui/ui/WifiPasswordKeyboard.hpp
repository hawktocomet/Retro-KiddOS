// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace KiddosUI {

inline constexpr int kWifiPasswordCharacterKeyWidth = 56;
inline constexpr int kWifiPasswordCharacterKeyHeight = 56;
inline constexpr int kWifiPasswordCharacterKeyGap = 8;
inline constexpr int kWifiPasswordCharacterRowY = 205;
inline constexpr int kWifiPasswordCharacterRowPitch = 70;
inline constexpr int kWifiPasswordActionKeyWidth = 112;
inline constexpr int kWifiPasswordActionKeyHeight = 62;
inline constexpr int kWifiPasswordActionKeyGap = 8;
inline constexpr int kWifiPasswordActionRowY = 430;
inline constexpr int kWifiPasswordActionRow = 3;
inline constexpr int kWifiPasswordModeColumn = 1;
inline constexpr int kWifiPasswordConnectColumn = 4;

inline std::vector<std::vector<std::string>> wifiPasswordKeyboardRows(
    bool symbols, bool shift) {
    std::vector<std::vector<std::string>> rows;
    if (symbols) {
        rows = {
            {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
            {"@", "#", "$", "%", "&", "-", "+", "(", ")"},
            {"!", "?", ":", ";", "'", "\"", ",", ".", "/"}
        };
    } else {
        rows = {
            {"q", "w", "e", "r", "t", "y", "u", "i", "o", "p"},
            {"a", "s", "d", "f", "g", "h", "j", "k", "l"},
            {"z", "x", "c", "v", "b", "n", "m"}
        };
        if (shift) {
            for (auto& row : rows)
                for (auto& key : row)
                    for (char& character : key)
                        character = static_cast<char>(character - 'a' + 'A');
        }
    }
    rows.push_back({"SHIFT", symbols ? "ABC" : "123", "SPACE", "CLEAR",
                    "CONNECT"});
    return rows;
}

inline void moveWifiPasswordKeyboard(int& row, int& column,
                                     int dx, int dy,
                                     bool symbols, bool shift) {
    const auto keys = wifiPasswordKeyboardRows(symbols, shift);
    row = (row + dy + static_cast<int>(keys.size())) %
          static_cast<int>(keys.size());
    const int count = static_cast<int>(keys[static_cast<std::size_t>(row)].size());
    column = std::clamp(column + dx, 0, count - 1);
}

inline void toggleWifiPasswordKeyboardMode(bool& symbols,
                                           int& row, int& column) {
    symbols = !symbols;
    const auto keys = wifiPasswordKeyboardRows(symbols, false);
    row = std::clamp(row, 0, static_cast<int>(keys.size()) - 1);
    column = std::clamp(column, 0,
        static_cast<int>(keys[static_cast<std::size_t>(row)].size()) - 1);
}

constexpr int wifiPasswordKeyRowWidth(int keyCount) noexcept {
    return keyCount * kWifiPasswordCharacterKeyWidth +
        (keyCount - 1) * kWifiPasswordCharacterKeyGap;
}

constexpr int wifiPasswordActionRowWidth(int keyCount) noexcept {
    return keyCount * kWifiPasswordActionKeyWidth +
        (keyCount - 1) * kWifiPasswordActionKeyGap;
}

constexpr int wifiPasswordKeyRowX(int keyCount) noexcept {
    return (720 - wifiPasswordKeyRowWidth(keyCount)) / 2;
}

constexpr int wifiPasswordActionRowX(int keyCount) noexcept {
    return (720 - wifiPasswordActionRowWidth(keyCount)) / 2;
}

} // namespace KiddosUI
