// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>

namespace KiddosUI {

inline constexpr int kWifiListPanelX = 32;
inline constexpr int kWifiListPanelY = 210;
inline constexpr int kWifiListPanelWidth = 656;
inline constexpr int kWifiListPanelHeight = 94;
inline constexpr int kWifiListRowPitch = 102;
inline constexpr int kWifiListVisibleRows = 4;
inline constexpr int kWifiListTextInset = 20;
inline constexpr int kWifiListTextWidth =
    kWifiListPanelWidth - 2 * kWifiListTextInset;
inline constexpr int kWifiListNameOffsetY = 12;
inline constexpr int kWifiListDetailOffsetY = 54;
inline constexpr int kWifiListMessageY = 632;
inline constexpr int kWifiListFooterY = 676;

inline const char* wifiScanActionLabel(bool inProgress, bool retryAvailable) {
    if (inProgress) return "SCANNING NETWORKS...";
    return retryAvailable ? "RETRY NETWORK SCAN" : "SCAN FOR NETWORKS";
}

inline const char* wifiNetworkActionLabel(bool retrySelectedNetwork) {
    return retrySelectedNetwork ? "A RETRY CONNECTION   X FORGET SAVED   B BACK"
                                : "A CONNECT/DISCONNECT/POWER   X FORGET SAVED   B BACK";
}

template <typename Measure>
std::string fitUtf8Text(const std::string& text, int maxWidth,
                        Measure measure) {
    if (text.empty() || maxWidth <= 0) return {};
    if (measure(text) <= maxWidth) return text;

    constexpr const char* ellipsis = "…";
    if (measure(ellipsis) > maxWidth) return {};
    std::string fitted;
    for (std::size_t offset = 0; offset < text.size();) {
        const unsigned char lead =
            static_cast<unsigned char>(text[offset]);
        std::size_t count = lead < 0x80 ? 1 :
            (lead & 0xe0) == 0xc0 ? 2 :
            (lead & 0xf0) == 0xe0 ? 3 :
            (lead & 0xf8) == 0xf0 ? 4 : 1;
        if (offset + count > text.size()) count = 1;
        for (std::size_t index = 1; index < count; ++index) {
            if ((static_cast<unsigned char>(text[offset + index]) & 0xc0) !=
                0x80) {
                count = 1;
                break;
            }
        }
        const std::string candidate = fitted +
            text.substr(offset, count) + ellipsis;
        if (measure(candidate) > maxWidth) break;
        fitted += text.substr(offset, count);
        offset += count;
    }
    return fitted + ellipsis;
}

} // namespace KiddosUI
