// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../screens/MusicTransportLayout.hpp"
#include "../screens/MusicTextLayout.hpp"

#include <cassert>

int main() {
    constexpr auto centers =
        KiddosUI::MusicTransportLayout::controlCentersX;
    static_assert(centers.size() == 5);
    assert((centers == std::array<int, 5>{90, 225, 360, 495, 630}));
    assert(centers.front() >= KiddosUI::MusicTransportLayout::buttonSize / 2);
    assert(centers.back() + KiddosUI::MusicTransportLayout::buttonSize / 2 <= 720);
    assert(centers.front() - 14 >= 0);
    assert(centers.back() + 24 <= 720);
    for (std::size_t index = 1; index < centers.size(); ++index)
        assert(centers[index] - centers[index - 1] == 135);
    assert(KiddosUI::MusicTransportLayout::centerY == 670);
    assert(KiddosUI::MusicTransportLayout::countY +
        KiddosUI::MusicTransportLayout::textLineHeight <=
        KiddosUI::MusicTransportLayout::progressY);
    assert(KiddosUI::MusicTransportLayout::progressY +
        KiddosUI::MusicTransportLayout::progressHeight <=
        KiddosUI::MusicTransportLayout::elapsedY);
    assert(KiddosUI::MusicTransportLayout::elapsedY +
        KiddosUI::MusicTransportLayout::textLineHeight <=
        KiddosUI::MusicTransportLayout::centerY -
            KiddosUI::MusicTransportLayout::buttonSize / 2);
    assert(KiddosUI::MusicTransportLayout::glyphY >=
        KiddosUI::MusicTransportLayout::centerY +
            KiddosUI::MusicTransportLayout::buttonSize / 2);
    assert(KiddosUI::MusicTransportLayout::storySeekHintY >=
        KiddosUI::MusicTransportLayout::progressY +
            KiddosUI::MusicTransportLayout::progressHeight);
    assert(KiddosUI::MusicTransportLayout::storySeekHintY +
        KiddosUI::MusicTransportLayout::textLineHeight + 5 <=
        KiddosUI::MusicTransportLayout::centerY -
            KiddosUI::MusicTransportLayout::buttonSize / 2);
    const KiddosUI::TextRegion title{
        KiddosUI::MusicTransportLayout::titleX,
        KiddosUI::MusicTransportLayout::titleY,
        KiddosUI::MusicTransportLayout::titleWidth,
        KiddosUI::MusicTransportLayout::titleHeight};
    const KiddosUI::TextRegion artist{
        KiddosUI::MusicTransportLayout::artistX,
        KiddosUI::MusicTransportLayout::artistY,
        KiddosUI::MusicTransportLayout::artistWidth,
        KiddosUI::MusicTransportLayout::artistHeight};
    assert(title.y + title.height <= artist.y);
    assert(artist.y + artist.height <= KiddosUI::MusicTransportLayout::countY);
    assert(KiddosUI::MusicTransportLayout::glyphY +
        KiddosUI::MusicTransportLayout::glyphHeight <= 720);

    const int metrics[][2] = {
        {620, 36}, {1420, 58}, {500, 17}, {1000, 44}, {0, 0}
    };
    for (const auto& metric : metrics) {
        const auto fitted = KiddosUI::fitTextToRegion(
            metric[0], metric[1], title);
        assert(fitted.x >= title.x && fitted.y >= title.y);
        assert(fitted.x + fitted.width <= title.x + title.width);
        assert(fitted.y + fitted.height <= title.y + title.height);
    }
    const auto longArtist = KiddosUI::fitTextToRegion(
        1000, 40, artist);
    assert(longArtist.x >= artist.x && longArtist.y >= artist.y);
    assert(longArtist.x + longArtist.width <= artist.x + artist.width);
    assert(longArtist.y + longArtist.height <= artist.y + artist.height);
    const auto missingArtist = KiddosUI::fitTextToRegion(92, 18, artist);
    assert(missingArtist.width > 0 && missingArtist.height > 0);
    return 0;
}
