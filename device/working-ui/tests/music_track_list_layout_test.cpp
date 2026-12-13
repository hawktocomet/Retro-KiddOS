// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../screens/MusicTrackListLayout.hpp"
#include "../screens/MusicTrackTextLayout.hpp"

#include <cmath>
#include <cstdio>

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
        else std::printf("PASS: %s\n", what);
    };
    static_assert(KiddosUI::MusicTrackListLayout::visibleRows == 5);
    static_assert(KiddosUI::MusicTrackListLayout::rowTop +
        (KiddosUI::MusicTrackListLayout::visibleRows - 1) *
            KiddosUI::MusicTrackListLayout::rowStep +
        KiddosUI::MusicTrackListLayout::rowHeight <= 634);
    check(KiddosUI::MusicTrackListLayout::viewportBottom <= 640,
          "five artwork rows fit the 720px music list viewport");
    int scroll = 0;
    KiddosUI::keepMusicTrackVisible(4, 5, scroll);
    check(scroll == 0, "five-track list keeps its fifth row visible without paging");
    KiddosUI::keepMusicTrackVisible(19, 20, scroll);
    check(scroll == 15, "large list scrolls to expose its last row");
    KiddosUI::keepMusicTrackVisible(0, 20, scroll);
    check(scroll == 0, "large list returns cleanly to its first row");

    KiddosUI::MusicTrackListScroll animator;
    animator.snapTo(0, 20);
    animator.transitionTo(1, 30);
    check(std::fabs(animator.position(95) - 0.5f) < 0.02f,
          "row-to-row scrolling eases smoothly through its midpoint");
    check(animator.position(160) == 1.0f,
          "scroll animation reaches the selected row");
    animator.transitionTo(15, 161);
    check(animator.position(161) == 15.0f,
          "large jumps snap to prevent unloaded rows during long transitions");
    auto metrics = [](const std::string& value) {
        int width = 0;
        for (unsigned char c : value)
            if ((c & 0xc0) != 0x80) width += c < 0x80 ? 10 : 18;
        return width;
    };
    const std::string longTitle =
        "An Extremely Long Track Title With A Unicode 🎵 Ending";
    const std::string fitted = KiddosUI::fitMusicTrackText(
        longTitle, 120, metrics);
    check(metrics(fitted) <= 120 && fitted.size() < longTitle.size() &&
              fitted.find("…") != std::string::npos,
          "long track titles truncate to measured width with a UTF-8 ellipsis");
    return failures ? 1 : 0;
}
