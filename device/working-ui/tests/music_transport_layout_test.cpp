// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../screens/MusicTransportLayout.hpp"

#include <cassert>

int main() {
    constexpr auto centers = KiddosUI::MusicTransportLayout::centersX;
    static_assert(centers.size() == 5);
    static_assert(centers[2] == 360);
    static_assert(centers[0] + centers[4] == 720);
    for (std::size_t index = 1; index < centers.size(); ++index)
        assert(centers[index] - centers[index - 1] == 32);
    assert(KiddosUI::MusicTransportLayout::centerY == 649);
    return 0;
}
