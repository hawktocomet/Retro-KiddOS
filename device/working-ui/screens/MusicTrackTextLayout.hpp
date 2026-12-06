// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <cstddef>
#include <string>

namespace KiddosUI {

template <class WidthOf>
std::string fitMusicTrackText(std::string value, int maximumWidth,
                              WidthOf widthOf) {
    if (value.empty() || maximumWidth <= 0) return {};
    if (widthOf(value) <= maximumWidth) return value;
    const std::string ellipsis = "…";
    while (!value.empty()) {
        std::size_t cut = value.size() - 1;
        while (cut > 0 &&
               (static_cast<unsigned char>(value[cut]) & 0xc0) == 0x80)
            --cut;
        value.resize(cut);
        const std::string candidate = value + ellipsis;
        if (widthOf(candidate) <= maximumWidth) return candidate;
    }
    return widthOf(ellipsis) <= maximumWidth ? ellipsis : std::string();
}

} // namespace KiddosUI
