// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../screens/MusicTransportLayout.hpp"

#include <cassert>

int main() {
    constexpr auto centers =
        KiddosUI::MusicTransportLayout::transportCentersX;
    static_assert(centers.size() == 3);
    static_assert(centers[1] == 360);
    static_assert(centers[0] + centers[2] == 720);
    for (std::size_t index = 1; index < centers.size(); ++index)
        assert(centers[index] - centers[index - 1] == 82);
    assert(centers.front() >= KiddosUI::MusicTransportLayout::buttonSize / 2);
    assert(centers.back() + KiddosUI::MusicTransportLayout::buttonSize / 2 <= 720);
    assert(KiddosUI::MusicTransportLayout::shuffleCenterX < centers.front());
    assert(KiddosUI::MusicTransportLayout::repeatCenterX > centers.back());
    assert(KiddosUI::MusicTransportLayout::centerY == 663);
    assert(KiddosUI::MusicTransportLayout::countY +
        KiddosUI::MusicTransportLayout::textLineHeight <=
        KiddosUI::MusicTransportLayout::progressY);
    assert(KiddosUI::MusicTransportLayout::progressY +
        KiddosUI::MusicTransportLayout::progressHeight <=
        KiddosUI::MusicTransportLayout::elapsedY);
    assert(KiddosUI::MusicTransportLayout::elapsedY +
        KiddosUI::MusicTransportLayout::textLineHeight <=
        KiddosUI::MusicTransportLayout::optionY);
    assert(KiddosUI::MusicTransportLayout::footerY >=
        KiddosUI::MusicTransportLayout::centerY +
        KiddosUI::MusicTransportLayout::buttonSize / 2);
    assert(KiddosUI::MusicTransportLayout::footerY +
        KiddosUI::MusicTransportLayout::textLineHeight <= 720);
    return 0;
}
