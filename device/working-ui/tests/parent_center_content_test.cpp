// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/ParentCenter.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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
    if (parent.items().size() != 3 ||
        std::any_of(parent.items().begin(), parent.items().end(),
            [](const auto& item) { return item.artwork.empty(); })) return 3;

    // The Direct Play selector assigns one valid item without changing the
    // collection. Every valid install already appears in Choose & Play.
    if (!parent.openDirectItemPicker() || parent.items().size() != 3) return 4;
    parent.moveItemList(1);
    if (parent.items()[static_cast<std::size_t>(parent.itemListSelection())].title !=
            "Beta" || !parent.assignSelectedItem() ||
        parent.slots()[0][0] != "gb/Beta.gb") return 5;
    const auto directAssignment = parent.slots()[0][0];
    if (!parent.togglePlayMode() ||
        parent.playMode() != KiddosLibrary::PlayMode::Choose ||
        parent.slots()[0][0] != directAssignment ||
        parent.items().size() != 3) return 6;

    // Choose & Play ordering starts alphabetically and uses A pickup, d-pad
    // movement, A drop/save, and B cancellation with restoration.
    if (!parent.openOrderEditor() || parent.orderItems().size() != 3 ||
        parent.orderItems()[0].title != "Alpha") return 7;
    const std::string beforeCancel = parent.itemReference(parent.orderItems()[0]);
    if (!parent.toggleOrderMove()) return 8;
    parent.moveOrderSelection(1);
    if (!parent.orderMovePending() || !parent.cancelOrderMove() ||
        parent.orderMovePending() ||
        parent.itemReference(parent.orderItems()[0]) != beforeCancel) return 9;
    if (!parent.toggleOrderMove()) return 10;
    parent.moveOrderSelection(1);
    if (!parent.toggleOrderMove()) return 11;
    KiddosLibrary::Experience saved{};
    if (!KiddosLibrary::loadExperience(config / "experience.conf", saved) ||
        saved.collectionOrder[0].size() != 3 ||
        saved.collectionOrder[0][0] != "gb/Beta.gb" ||
        saved.collectionOrder[0][1] != "gb/Alpha.gb") {
        std::cerr << "order after placement:";
        for (const auto& value : saved.collectionOrder[0])
            std::cerr << ' ' << value;
        std::cerr << '\n';
        return 12;
    }

    // New installs append after the saved order on configuration load.
    file(roms / "gb/New Import.gb");
    file(roms / "gb/New Import.png");
    ParentCenterController afterImport(roms, config, {cores});
    if (!afterImport.initialize()) return 13;
    afterImport.openCategory(KiddosLibrary::Category::Games);
    if (afterImport.items().size() != 4 ||
        afterImport.items().back().title != "New Import" ||
        !KiddosLibrary::loadExperience(config / "experience.conf", saved) ||
        saved.collectionOrder[0].back() != "gb/New Import.gb") return 14;

    // The artwork list is also the explicit game settings entry point. Platform
    // remains visible item metadata, with no filter state in the controller.
    if (!afterImport.openGameList() || afterImport.items().size() != 4 ||
        afterImport.items()[0].platform.empty() ||
        !afterImport.openGameProgress() ||
        afterImport.selectedProgressGameName() != "Beta") return 15;

    // Direct assignment and Choose order remain independent after a round trip.
    const auto savedOrder = saved.collectionOrder[0];
    if (!afterImport.togglePlayMode() ||
        afterImport.playMode() != KiddosLibrary::PlayMode::Direct ||
        afterImport.slots()[0][0] != directAssignment ||
        !KiddosLibrary::loadExperience(config / "experience.conf", saved) ||
        saved.collectionOrder[0] != savedOrder) return 16;

    std::ifstream configFile(config / "experience.conf");
    const std::string configText((std::istreambuf_iterator<char>(configFile)),
                                 std::istreambuf_iterator<char>());
    if (configText.find("KIDDOS_EXPERIENCE_V5") != 0 ||
        configText.find("approval") != std::string::npos ||
        !fs::exists(roms / "gb/New Import.gb")) return 17;

    fs::remove_all(root);
    std::cout << "PASS: Direct Play, full installed collections, artwork lists, ordering, and game settings\n";
    return 0;
}
