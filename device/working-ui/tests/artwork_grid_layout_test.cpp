// SPDX-License-Identifier: GPL-3.0-or-later

#include "../ui/ArtworkGridLayout.hpp"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
    using KiddosUI::artworkGridTileRect;
    const auto a = artworkGridTileRect(0);
    const auto b = artworkGridTileRect(1);
    const auto c = artworkGridTileRect(2);
    const auto d = artworkGridTileRect(3);
    assert(a.x == 16 && a.y == 92 && a.width == 338 && a.height == 300);
    assert(b.x == 366 && b.y == 92 && b.width == 338 && b.height == 300);
    assert(c.x == 16 && c.y == 404 && c.width == 338 && c.height == 300);
    assert(d.x == 366 && d.y == 404 && d.width == 338 && d.height == 300);
    for (const auto& tile : std::array{a, b, c, d}) {
        assert(tile.x >= 0 && tile.y >= 0);
        assert(tile.x + tile.width <= KiddosUI::kArtworkGridWidth);
        assert(tile.y + tile.height <= KiddosUI::kArtworkGridHeight);
    }
    const auto invalid = artworkGridTileRect(4);
    assert(invalid.width == 0 && invalid.height == 0);
    assert(KiddosUI::kArtworkPageTransitionMs == 130);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 100) == 56);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 165) == 28);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 230) == 0);
    assert(KiddosUI::artworkPageTransitionOffset(-1, 100, 100) == -56);
    assert(KiddosUI::artworkPageTransitionOffset(1, UINT32_MAX - 40, 30) > 0);
    return 0;
}
