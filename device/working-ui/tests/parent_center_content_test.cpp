// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/ParentCenter.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    char temporary[] = "/tmp/kiddos-parent-content-XXXXXX";
    char* directory = mkdtemp(temporary);
    if (!directory) return 1;
    const fs::path root(directory);
    const fs::path roms = root / "roms";
    const fs::path config = root / "config";
    const fs::path cores = root / "cores";
    fs::create_directories(roms / "gb");
    fs::create_directories(roms / "gba");
    fs::create_directories(cores);

    auto file = [](const fs::path& path) {
        fs::create_directories(path.parent_path());
        std::ofstream(path) << "content";
    };
    file(cores / "gambatte_libretro.so");
    file(cores / "mgba_libretro.so");
    file(roms / "gb/Alpha.gb");
    file(roms / "gb/Alpha.png");
    file(roms / "gb/Beta.gb");
    file(roms / "gb/Beta.png");
    file(roms / "gba/Colorful.gba");
    file(roms / "gba/Colorful.png");

    ParentCenterController parent(roms, config, {cores});
    if (!parent.initialize()) return 2;
    parent.openCategory(KiddosLibrary::Category::Games);
    auto byTitle = [&](const std::string& title) {
        return std::find_if(parent.items().begin(), parent.items().end(),
            [&](const auto& item) { return item.title == title; });
    };
    if (parent.items().size() != 3 || parent.itemApproved(*byTitle("Alpha")) ||
        parent.itemApproved(*byTitle("Beta")) ||
        parent.itemApproved(*byTitle("Colorful"))) return 3;

    // A new import remains hidden after the Parent Center is already configured.
    file(roms / "gb/New Import.gb");
    file(roms / "gb/New Import.png");
    parent.openCategory(KiddosLibrary::Category::Games);
    auto newImport = byTitle("New Import");
    if (newImport == parent.items().end() || parent.itemApproved(*newImport))
        return 4;

    // A direct assignment is approved and remains assigned after mode changes.
    parent.moveLibrary(parent.libraryItemOffset() + 1);
    if (!parent.assignSelected() || parent.slots()[0][0] != "gb/Beta.gb" ||
        !parent.togglePlayMode() ||
        parent.playMode() != KiddosLibrary::PlayMode::Choose)
        return 5;
    auto beta = byTitle("Beta");
    if (beta == parent.items().end() || !parent.itemApproved(*beta)) return 6;

    // Filtered bulk approval affects only the selected platform scope.
    parent.cyclePlatformFilter(1); // All platforms -> GB.
    if (!parent.bulkSetVisible(true)) return 7;
    parent.cyclePlatformFilter(1); // GBA.
    parent.cyclePlatformFilter(1); // All platforms.
    auto colorful = byTitle("Colorful");
    auto alpha = byTitle("Alpha");
    beta = byTitle("Beta");
    if (colorful == parent.items().end() || alpha == parent.items().end() ||
        beta == parent.items().end() || parent.itemApproved(*colorful) ||
        !parent.itemApproved(*alpha) || !parent.itemApproved(*beta)) return 8;

    // A bulk hide that includes a direct assignment is blocked atomically.
    if (parent.bulkSetVisible(false) || !parent.itemApproved(*beta)) return 9;

    if (!parent.bulkSetVisible(true)) return 10;
    if (!parent.toggleItemOrder() ||
        parent.itemOrder() != KiddosLibrary::ItemOrder::Manual ||
        !parent.openOrderEditor() || parent.orderItems().size() != 4)
        return 11;

    // A picks, Up/Down moves, B cancels an unfinished edit.
    const std::string beforeCancel = parent.itemReference(parent.orderItems()[0]);
    if (!parent.toggleOrderMove()) return 12;
    parent.moveOrderSelection(1);
    if (!parent.cancelOrderMove() || parent.orderMovePending() ||
        parent.itemReference(parent.orderItems()[0]) != beforeCancel) return 13;

    // Dropping with A persists manual ordering; new approval appends to it.
    if (!parent.toggleOrderMove()) return 14;
    parent.moveOrderSelection(1);
    if (!parent.toggleOrderMove()) return 15;
    KiddosLibrary::Experience saved{};
    if (!KiddosLibrary::loadExperience(config / "experience.conf", saved) ||
        saved.itemOrder[0] != KiddosLibrary::ItemOrder::Manual ||
        saved.approvedItems[0].size() != 4) return 16;

    file(roms / "gb/Another Import.gb");
    file(roms / "gb/Another Import.png");
    parent.openCategory(KiddosLibrary::Category::Games);
    auto appended = std::find_if(parent.items().begin(), parent.items().end(),
        [&](const auto& item) { return item.title == "Another Import"; });
    if (appended == parent.items().end() || parent.itemApproved(*appended))
        return 17;
    const std::string appendedRef = parent.itemReference(*appended);
    parent.moveLibrary(parent.libraryItemOffset() +
        static_cast<int>(appended - parent.items().begin()));
    if (!parent.assignSelected() || !KiddosLibrary::loadExperience(
            config / "experience.conf", saved) ||
        saved.approvedItems[0].back() != appendedRef) return 18;

    // Switching back to Direct retains approved collection membership.
    const auto approvedBefore = saved.approvedItems[0];
    if (!parent.togglePlayMode() ||
        parent.playMode() != KiddosLibrary::PlayMode::Direct ||
        !KiddosLibrary::loadExperience(config / "experience.conf", saved) ||
        saved.approvedItems[0] != approvedBefore ||
        parent.slots()[0][0] != "gb/Beta.gb") return 19;

    fs::remove_all(root);
    std::cout << "PASS: Parent Center approval, scope, ordering, and mode persistence\n";
    return 0;
}
