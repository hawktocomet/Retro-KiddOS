// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/WifiPasswordKeyboard.hpp"
#include "../ui/WifiScreenLayout.hpp"

#include <cassert>
#include <string>

namespace {
bool validUtf8(const std::string& value) {
    for (std::size_t i = 0; i < value.size();) {
        const auto lead = static_cast<unsigned char>(value[i]);
        const std::size_t count = lead < 0x80 ? 1 :
            (lead & 0xe0) == 0xc0 ? 2 :
            (lead & 0xf0) == 0xe0 ? 3 :
            (lead & 0xf8) == 0xf0 ? 4 : 0;
        if (!count || i + count > value.size()) return false;
        for (std::size_t j = 1; j < count; ++j)
            if ((static_cast<unsigned char>(value[i + j]) & 0xc0) != 0x80)
                return false;
        i += count;
    }
    return true;
}
} // namespace

int main() {
    using namespace KiddosUI;
    assert(std::string(wifiScanActionLabel(false, false)) ==
           "SCAN FOR NETWORKS");
    assert(std::string(wifiScanActionLabel(true, false)) ==
           "SCANNING NETWORKS...");
    assert(std::string(wifiScanActionLabel(false, true)) ==
           "RETRY NETWORK SCAN");
    assert(std::string(wifiNetworkActionLabel(true)) ==
           "A RETRY CONNECTION   X FORGET SAVED   B BACK");
    assert(std::string(wifiNetworkActionLabel(false)) ==
           "A CONNECT/DISCONNECT/POWER   X FORGET SAVED   B BACK");

    const auto letters = wifiPasswordKeyboardRows(false, false);
    assert(letters.size() == 4);
    assert(letters[3].size() == 5);
    for (const auto& row : letters)
        for (const auto& key : row) assert(key != "BKSP");
    assert(letters[3][1] == "123");
    assert(letters[3][4] == "CONNECT");

    const auto symbols = wifiPasswordKeyboardRows(true, false);
    assert(symbols[3][1] == "ABC");
    int row = kWifiPasswordActionRow;
    int column = kWifiPasswordModeColumn;
    bool symbolMode = false;
    const std::string passwordBeforeModeSwitch = "saved-password";
    toggleWifiPasswordKeyboardMode(symbolMode, row, column);
    assert(symbolMode && row == kWifiPasswordActionRow &&
           column == kWifiPasswordModeColumn);
    assert(wifiPasswordKeyboardRows(symbolMode, false)[3][column] == "ABC");
    toggleWifiPasswordKeyboardMode(symbolMode, row, column);
    assert(!symbolMode && row == kWifiPasswordActionRow &&
           column == kWifiPasswordModeColumn);
    assert(passwordBeforeModeSwitch == "saved-password");

    row = kWifiPasswordActionRow;
    column = kWifiPasswordConnectColumn;
    moveWifiPasswordKeyboard(row, column, 0, -1, false, false);
    assert(row == 2 && column == 4);
    moveWifiPasswordKeyboard(row, column, 0, 1, false, false);
    assert(row == kWifiPasswordActionRow &&
           column == kWifiPasswordConnectColumn);
    moveWifiPasswordKeyboard(row, column, 1, 0, false, false);
    assert(column == kWifiPasswordConnectColumn);

    static_assert(wifiPasswordKeyRowX(10) >= 0);
    static_assert(wifiPasswordKeyRowX(10) + wifiPasswordKeyRowWidth(10) <= 720);
    static_assert(wifiPasswordActionRowX(5) >= 0);
    static_assert(wifiPasswordActionRowX(5) + wifiPasswordActionRowWidth(5) <= 720);
    static_assert(kWifiPasswordCharacterRowY + 2 * kWifiPasswordCharacterRowPitch +
                      kWifiPasswordCharacterKeyHeight <=
                  kWifiPasswordActionRowY);
    static_assert(kWifiPasswordActionRowY + kWifiPasswordActionKeyHeight < 555);

    static_assert(kWifiListPanelY + (kWifiListVisibleRows - 1) *
                      kWifiListRowPitch + kWifiListPanelHeight <=
                  kWifiListMessageY);
    static_assert(kWifiListNameOffsetY < kWifiListDetailOffsetY);
    static_assert(kWifiListDetailOffsetY + 16 < kWifiListPanelHeight);
    static_assert(kWifiListMessageY + 16 < kWifiListFooterY);
    const std::string longName = "Family living room guest network";
    const auto fitted = fitUtf8Text(longName, 12,
        [](const std::string& text) { return static_cast<int>(text.size()); });
    assert(fitted.size() <= 12 && fitted.compare(fitted.size() - 3, 3,
                                                "…") == 0);
    const std::string unicode = "abc€defgh";
    const auto unicodeFitted = fitUtf8Text(unicode, 5,
        [](const std::string& text) {
            int points = 0;
            for (const unsigned char byte : text)
                if ((byte & 0xc0) != 0x80) ++points;
            return points;
        });
    assert(validUtf8(unicodeFitted));
    assert(unicodeFitted.compare(unicodeFitted.size() - 3, 3, "…") == 0);
}
