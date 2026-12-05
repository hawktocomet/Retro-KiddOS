// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../services/LibraryData.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

class ParentCenterController {
public:
    enum class MenuAction { OpenLibrary, OpenWifi, OpenAudio, ChangePin };

    int menuSelection() const;
    void setMenuSelection(int selection);
    void moveMenuSelection(int delta);
    MenuAction selectedMenuAction() const;
    KiddosLibrary::Category selectedCategory() const;

    ParentCenterController();

    bool initialize();

    void openCategory(KiddosLibrary::Category category);
    void openLibrary();

    void moveSlot(int rowDelta, int columnDelta);
    void moveLibrary(int delta);

    bool assignSelected();
    bool clearSelectedSlot();
    int audioMaximum() const;
    bool adjustAudioMaximum(int direction);

    const KiddosLibrary::Slots& slots() const;
    const std::vector<KiddosLibrary::Item>& items() const;
    KiddosLibrary::Category category() const;
    int slotSelection() const;
    int librarySelection() const;
    int libraryScroll() const;
    bool ready() const;

    const char* categoryName() const;
    std::string itemReference(const KiddosLibrary::Item& item) const;

private:
    KiddosLibrary::Slots slots_{};
    const std::filesystem::path slotsPath_ =
        "/storage/.config/kiddos/slots.conf";
    const std::filesystem::path romRoot_ = "/storage/roms";

    bool ready_ = false;
    int menuSelection_ = 0;
    KiddosLibrary::Category category_ = KiddosLibrary::Category::Games;
    int slotSelection_ = 0;
    int librarySelection_ = 0;
    int libraryScroll_ = 0;
    std::vector<KiddosLibrary::Item> items_;
    int audioMaximum_ = 40;
    bool audioSettingsReady_ = true;

    bool persistSlots();
};
