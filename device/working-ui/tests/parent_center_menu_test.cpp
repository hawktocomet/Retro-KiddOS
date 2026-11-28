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
          parent.selectedMenuAction() == Action::ChangePin,
          "sixth entry changes PIN");

    parent.moveMenuSelection(1);
    check(parent.menuSelection() == 0,
          "menu wraps from last entry to first");

    parent.moveMenuSelection(-1);
    check(parent.menuSelection() == 5,
          "menu wraps backward from first to last");

    parent.setMenuSelection(0);
    check(parent.menuSelection() == 0,
          "PIN unlock can select first entry");

    parent.setMenuSelection(5);
    check(parent.menuSelection() == 5 &&
          parent.selectedMenuAction() == Action::ChangePin,
          "PIN change can select Change PIN");

    parent.setMenuSelection(99);
    check(parent.menuSelection() == 5,
          "menu selection clamps at upper bound");

    parent.setMenuSelection(-1);
    check(parent.menuSelection() == 0,
          "menu selection clamps at lower bound");

    return failures == 0 ? 0 : 1;
}
