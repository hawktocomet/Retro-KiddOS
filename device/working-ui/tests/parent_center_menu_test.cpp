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
    check(parent.categoryMenuRowCount() == 3 &&
          parent.directAssignmentName() == "No item selected",
          "Movies adds playback scaling without changing its first actions");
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
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Stretch,
          "turning the bezel on preserves the stored Fit/Stretch preference");
    parent.moveGameDisplaySelection(1);
    check(parent.gameDisplaySettingSelection() == 1,
          "bezel profile still allows independent screen-effect selection");
    parent.moveGameDisplaySelection(1);
    check(parent.gameDisplaySettingSelection() == 3 &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Stretch,
          "bezel disables scaling changes and skips directly to GB palette");
    check(parent.gameDisplaySettingSelection() == 3 &&
          parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().gameBoyPalette ==
              KiddosGames::GameBoyPalette::ClassicGreen,
          "GB palette choices persist independently of individual game progress");
    parent.moveGameDisplaySelection(-3);
    check(parent.gameDisplaySettingSelection() == 0 &&
          parent.adjustGameDisplaySetting(1) &&
          !parent.gameDisplayProfile().bezelEnabled &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Stretch,
          "disabling bezel restores the previously saved scaling preference");
    parent.moveGameDisplaySelection(2);
    check(parent.gameDisplaySettingSelection() == 2 &&
          parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit &&
          parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Stretch,
          "game scaling cycles only between Fit and Stretch");
    check(parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "Fit remains the migrated replacement for integer scaling");
    parent.moveGameDisplaySelection(-2);
    check(parent.gameDisplaySettingSelection() == 0 &&
          parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().bezelEnabled &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "enabling bezel preserves the selected Fit preference");
    parent.moveGameDisplaySelection(2);
    check(parent.gameDisplaySettingSelection() == 3 &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "bezel disables scaling edits without changing the saved preference");
    parent.moveGameDisplaySelection(-3);
    check(parent.gameDisplaySettingSelection() == 0 &&
          parent.adjustGameDisplaySetting(1) &&
          !parent.gameDisplayProfile().bezelEnabled &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "disabling bezel restores the saved Fit preference");
    check(parent.backGameDisplayLevel() && !parent.gameDisplayEditing() &&
          !parent.backGameDisplayLevel(),
          "B returns from profile editing to platforms, then to the Games menu");

    parent.openCategory(Category::Movies);
    check(parent.categoryMenuRowCount() == 3 &&
          parent.openMediaDisplaySettings(Category::Movies) &&
          parent.mediaDisplayScaling() == KiddosDisplay::Scaling::Fit,
          "Movies exposes its own playback scaling setting with Fit default");
    check(parent.adjustMediaDisplayScaling(1) &&
          parent.mediaDisplayScaling() == KiddosDisplay::Scaling::Stretch,
          "Movies can save Stretch independently");
    parent.openCategory(Category::TVShows);
    check(parent.categoryMenuRowCount() == 3 &&
          parent.openMediaDisplaySettings(Category::TVShows) &&
          parent.mediaDisplayScaling() == KiddosDisplay::Scaling::Fit,
          "TV Shows has an independent Fit default");
    check(parent.adjustMediaDisplayScaling(1) &&
          parent.mediaDisplayScaling() == KiddosDisplay::Scaling::Stretch,
          "TV Shows can save Stretch independently");
    check(parent.openMediaDisplaySettings(Category::Movies) &&
          parent.mediaDisplayScaling() == KiddosDisplay::Scaling::Stretch,
          "Movies scaling persists independently from TV Shows");

    check(parent.openGameDisplaySettings(),
          "Arcade display settings use the existing per-platform editor");
    parent.moveGameDisplayPlatform(8);
    check(parent.selectedGameDisplayPlatform() &&
          parent.selectedGameDisplayPlatform()->id == "arcade" &&
          parent.selectGameDisplayPlatform(),
          "Arcade profile remains sourced from the supported platform registry");
    parent.moveGameDisplaySelection(1);
    parent.moveGameDisplaySelection(1);
    check(parent.gameDisplaySettingSelection() == 2,
          "Arcade scaling is initially available before bezel mode");
    parent.moveGameDisplaySelection(1);
    check(parent.gameDisplaySettingSelection() == 2,
          "Arcade has no fourth orientation setting");
    check(parent.adjustGameDisplaySetting(1) &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "Arcade retains Fit as its saved scaling preference");
    parent.moveGameDisplaySelection(-2);
    check(parent.gameDisplaySettingSelection() == 0 &&
          parent.adjustGameDisplaySetting(1),
          "Arcade bezel can be enabled without changing saved scaling");
    parent.moveGameDisplaySelection(1);
    parent.moveGameDisplaySelection(1);
    check(parent.gameDisplaySettingSelection() == 1,
          "bezel mode skips scaling and exposes no orientation selector");
    check(parent.backGameDisplayLevel() &&
          parent.openGameDisplaySettings(),
          "Arcade display settings remain saved after leaving the editor");
    parent.moveGameDisplayPlatform(8);
    check(parent.selectGameDisplayPlatform() &&
          parent.gameDisplayProfile().bezelEnabled &&
          parent.gameDisplayProfile().screenScaling ==
              KiddosDisplay::Scaling::Fit,
          "reopening Arcade restores its bezel and saved Fit preference");

    fs::remove_all(root);
    return failures == 0 ? 0 : 1;
}
