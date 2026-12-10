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
    const auto portrait = KiddosUI::artworkContainRect(a, 600, 900);
    assert(portrait.width == 200 && portrait.height == 300);
    assert(portrait.x == a.x + 69 && portrait.y == a.y);
    const auto square = KiddosUI::artworkContainRect(a, 500, 500);
    assert(square.width == 300 && square.height == 300);
    assert(square.x == a.x + 19 && square.y == a.y);
    const auto landscape = KiddosUI::artworkContainRect(a, 900, 600);
    assert(landscape.width == 338 && landscape.height == 225);
    assert(landscape.x == a.x && landscape.y == a.y + 37);
    const auto invalidArtwork = KiddosUI::artworkContainRect(a, 0, 900);
    assert(invalidArtwork.width == 0 && invalidArtwork.height == 0);
    const auto badge = KiddosUI::artworkCategoryBadgeRect(a);
    const auto icon = KiddosUI::artworkCategoryIconRect(a);
    assert(badge.x == 274 && badge.y == 312 &&
           badge.width == 68 && badge.height == 68);
    assert(icon.x == 284 && icon.y == 322 &&
           icon.width == 48 && icon.height == 48);
    assert(KiddosUI::kArtworkPageTransitionMs == 130);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 100) == 56);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 165) == 28);
    assert(KiddosUI::artworkPageTransitionOffset(1, 100, 230) == 0);
    assert(KiddosUI::artworkPageTransitionOffset(-1, 100, 100) == -56);
    assert(KiddosUI::artworkPageTransitionOffset(1, UINT32_MAX - 40, 30) > 0);
    return 0;
}
