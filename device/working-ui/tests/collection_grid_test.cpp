// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "navigation/CollectionGrid.hpp"

#include <iostream>

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        std::cout << (ok ? "PASS: " : "FAIL: ") << message << '\n';
        if (!ok) ++failures;
    };

    int selected = 1;
    check(KiddosUI::CollectionGrid::move(selected, 5, 1) && selected == 4,
          "Right advances at the edge and preserves the selected row");
    check(!KiddosUI::CollectionGrid::move(selected, 5, 1) && selected == 4,
          "incomplete final page does not wrap or select a missing item");
    check(KiddosUI::CollectionGrid::move(selected, 5, -1) && selected == 1,
          "Left at the page edge returns to the previous page and row");
    check(KiddosUI::CollectionGrid::move(selected, 5, -1) && selected == 0,
          "Left within a row moves to its neighboring item");

    selected = 3;
    check(KiddosUI::CollectionGrid::move(selected, 6, 1) && selected == 5,
          "short next page falls back safely while preserving row where possible");
    check(!KiddosUI::CollectionGrid::move(selected, 6, 2) && selected == 5,
          "Down on an incomplete page leaves selection in bounds");

    selected = 0;
    check(!KiddosUI::CollectionGrid::move(selected, 8, -1) && selected == 0,
          "first page does not wrap to the final page");
    check(KiddosUI::CollectionGrid::page(selected, 8, 1) && selected == 4,
          "optional next-page shortcut advances by four items");
    check(KiddosUI::CollectionGrid::page(selected, 8, -1) && selected == 0,
          "optional previous-page shortcut returns without wrapping");
    selected = 7;
    check(KiddosUI::CollectionGrid::normalize(selected, 5) && selected == 4,
          "catalog shrink clamps a remembered selection safely");
    selected = 6;
    int rememberedPage = KiddosUI::CollectionGrid::pageStart(selected);
    check(!KiddosUI::CollectionGrid::normalize(selected, 9) &&
              selected == 6 && rememberedPage == 4 &&
              KiddosUI::CollectionGrid::pageStart(selected) == rememberedPage,
          "reopening Choose & Play restores a valid remembered selection and page");

    return failures == 0 ? 0 : 1;
}
