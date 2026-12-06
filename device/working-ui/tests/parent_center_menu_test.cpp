// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/ParentCenter.hpp"

#include <cstdio>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}
}

int main() {
    ParentCenterController parent;

    using Action = ParentCenterController::MenuAction;
    using Category = KiddosLibrary::Category;

    check(parent.menuSelection() == 0, "menu starts at Games");
    check(parent.selectedMenuAction() == Action::OpenLibrary,
          "first four entries open a library category");
    check(parent.selectedCategory() == Category::Games,
          "first menu entry selects Games");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 1 &&
          parent.selectedCategory() == Category::Movies,
          "menu moves down to Movies");

    parent.moveMenuSelection(1);
    check(parent.selectedCategory() == Category::Music,
          "menu selects Music");

    parent.moveMenuSelection(1);
    check(parent.selectedCategory() == Category::TVShows,
          "menu selects TV Shows");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 4 &&
          parent.selectedMenuAction() == Action::OpenWifi,
          "fifth entry opens Wi-Fi");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 5 &&
          parent.selectedMenuAction() == Action::OpenAudio,
          "sixth entry opens Sound and Display settings");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 6 &&
          parent.selectedMenuAction() == Action::OpenAppearance,
          "seventh entry opens Appearance");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 7 &&
          parent.selectedMenuAction() == Action::ChangePin,
          "eighth entry changes PIN");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 8 &&
          parent.selectedMenuAction() == Action::OpenDeviceInfo,
          "ninth entry opens Device Information");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 0,
          "menu wraps from last entry to first");

    parent.moveMenuSelection(-1);
    check(parent.menuSelection() == 8,
          "menu wraps backward from first to last");

    parent.setMenuSelection(0);
    check(parent.menuSelection() == 0,
          "PIN unlock can select first entry");

    parent.setMenuSelection(7);
    check(parent.menuSelection() == 7 &&
          parent.selectedMenuAction() == Action::ChangePin,
          "PIN change can select Change PIN");

    parent.setMenuSelection(99);
    check(parent.menuSelection() == 8,
          "menu selection clamps at upper bound");

    parent.setMenuSelection(-1);
    check(parent.menuSelection() == 0,
          "menu selection clamps at lower bound");

    parent.openCategory(Category::Games);
    check(parent.slotSelection() == 0, "slot grid starts at top-left");

    parent.moveSlot(0, 1);
    check(parent.slotSelection() == 1, "right moves to top-right slot");

    parent.moveSlot(1, 0);
    check(parent.slotSelection() == 3,
          "down preserves column and moves to bottom-right");

    parent.moveSlot(0, -1);
    check(parent.slotSelection() == 2, "left moves to bottom-left slot");

    parent.moveSlot(-1, 0);
    check(parent.slotSelection() == 0,
          "up preserves column and moves to top-left");

    parent.moveSlot(-1, 0);
    parent.moveSlot(0, -1);
    check(parent.slotSelection() == 0, "top and left edges do not wrap");

    parent.moveSlot(0, 1);
    parent.moveSlot(0, 1);
    check(parent.slotSelection() == 1, "right edge does not wrap");

    parent.moveSlot(1, 0);
    parent.moveSlot(1, 0);
    check(parent.slotSelection() == 3, "bottom edge does not wrap");

    parent.openLibrary();
    parent.moveLibrary(1);
    check(parent.librarySelection() == 1 && parent.libraryScroll() == 0,
          "empty library exposes the clear action after the mode row");

    parent.moveLibrary(-1);
    check(parent.librarySelection() == 0 && parent.libraryScroll() == 0,
          "empty library keeps the mode row at the top");

    parent.openCategory(Category::Music);
    check(parent.libraryItemOffset() == 5,
          "content list exposes mode, clear, filters, ordering, and bulk controls");
    parent.openLibrary();
    parent.moveLibrary(4);
    check(parent.librarySelection() == 4,
          "empty music library exposes all five content controls");
    parent.moveLibrary(1);
    check(parent.librarySelection() == 4,
          "empty music library does not expose phantom configuration rows");
    parent.openCategory(Category::Games);
    check(parent.libraryItemOffset() == 5,
          "all categories share the same five content control rows");

    return failures == 0 ? 0 : 1;
}
