// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/ParentCenter.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    std::cout << (condition ? "PASS: " : "FAIL: ") << description << '\n';
    if (!condition) ++failures;
}

void file(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << "data";
}
}

int main() {
    char temporary[] = "/tmp/kiddos-parent-menu-XXXXXX";
    char* directory = mkdtemp(temporary);
    if (!directory) return 1;
    const fs::path root(directory);
    const fs::path roms = root / "roms";
    const fs::path config = root / "config";
    const fs::path cores = root / "cores";
    file(roms / "movies/Film.mp4");
    file(roms / "movies/Film.png");
    file(roms / "gb/Tetris.gb");
    file(roms / "gb/Tetris.png");
    file(cores / "gambatte_libretro.so");

    ParentCenterController parent(roms, config, {cores});
    using Action = ParentCenterController::MenuAction;
    using Category = KiddosLibrary::Category;
    check(parent.initialize(), "Parent Center loads simplified content settings");
    check(parent.menuSelection() == 0 &&
          parent.selectedMenuAction() == Action::OpenLibrary &&
          parent.selectedCategory() == Category::Games,
          "navigation starts at Games");
    for (int index = 0; index < 3; ++index) parent.moveMenuSelection(1);
    check(parent.selectedCategory() == Category::TVShows,
          "vertical navigation reaches TV Shows in the Content section");
    parent.moveMenuSelection(1);
    check(parent.selectedMenuAction() == Action::OpenWifi,
          "Device section starts with Wi-Fi");
    parent.moveMenuSelection(1);
    check(parent.selectedMenuAction() == Action::OpenAudio,
          "Sound and Display is a direct Parent Center destination");
    parent.moveMenuSelection(1);
    check(parent.selectedMenuAction() == Action::OpenAppearance,
          "Appearance is a direct Parent Center destination");
    parent.moveMenuSelection(1);
    check(parent.selectedMenuAction() == Action::ChangePin,
          "Security section exposes Change PIN");
    parent.moveMenuSelection(1);
    check(parent.selectedMenuAction() == Action::OpenDeviceInfo,
          "Information section exposes Device Information");

    parent.openCategory(Category::Movies);
    check(parent.categoryMenuRowCount() == 2 &&
          parent.directAssignmentName() == "No item selected",
          "non-game Direct Play menu contains mode and item selection only");
    parent.moveLibrary(1);
    check(parent.librarySelection() == 1 && parent.openDirectItemPicker() &&
          parent.items().size() == 1,
          "Direct Play item selection opens a valid artwork-backed catalog");
    check(parent.assignSelectedItem() &&
          parent.directAssignmentName() == "Film",
          "A assignment path stores and reports the selected Direct Play item");
    check(parent.togglePlayMode() &&
          parent.playMode() == KiddosLibrary::PlayMode::Choose &&
          parent.directAssignmentName() == "Film",
          "switching modes retains the independent Direct Play assignment");
    parent.openLibrary();
    parent.moveLibrary(1);
    check(parent.librarySelection() == 1 && parent.openOrderEditor() &&
          parent.orderItems().size() == 1,
          "Choose and Play exposes one Arrange action for the complete collection");

    parent.openCategory(Category::Games);
    check(parent.categoryMenuRowCount() == 5,
          "Games additionally exposes game settings, Easy Mode, and visual profiles");
    parent.moveLibrary(99);
    check(parent.librarySelection() == 4,
          "Games category menu clamps to its last visible action");
    parent.moveLibrary(-99);
    check(parent.librarySelection() == 0,
          "category menu clamps to its first visible action");
    check(parent.systemVisualStyleRows().size() == 1 &&
          parent.systemVisualStyleRows()[0].find("ORIGINAL") != std::string::npos,
          "legacy system style data continues to report the validated Original default");
    check(parent.openGameDisplaySettings() &&
          parent.gameDisplayPlatformCount() == 9 &&
          !parent.gameDisplayEditing(),
          "game display settings enumerate the distinct supported platform registry");
    check(parent.selectedGameDisplayPlatform() &&
          parent.selectedGameDisplayPlatform()->id == "gb" &&
          parent.selectGameDisplayPlatform() && parent.gameDisplayEditing(),
          "first platform opens its independent profile editor");
    check(parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().bezelEnabled &&
          parent.gameDisplayProfile().screenSize ==
              KiddosGames::GameScreenSize::MaximumFit,
          "turning the bezel on preserves aspect ratio automatically");
    parent.moveGameDisplaySelection(3);
    check(parent.gameDisplaySettingSelection() == 3 &&
          parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().gameBoyPalette ==
              KiddosGames::GameBoyPalette::ClassicGreen,
          "GB palette choices persist independently of individual game progress");
    check(parent.backGameDisplayLevel() && !parent.gameDisplayEditing() &&
          !parent.backGameDisplayLevel(),
          "B returns from profile editing to platforms, then to the Games menu");

    fs::remove_all(root);
    return failures == 0 ? 0 : 1;
}
