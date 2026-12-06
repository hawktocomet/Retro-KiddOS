// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../services/LibraryData.hpp"
#include "../services/GameProgressStore.hpp"
#include "../services/GameAssistanceStore.hpp"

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
    bool togglePlayMode();
    bool toggleMusicShuffle();
    bool toggleMusicRepeatPlaylist();
    bool moveApprovedItem(int direction);
    bool musicShuffle() const;
    bool musicRepeatPlaylist() const;
    int libraryItemOffset() const;
    int audioMaximum() const;
    bool adjustAudioMaximum(int direction);
    bool openGameProgress();
    void moveGameProgressSelection(int delta);
    bool applyGameProgressSelection();
    KiddosGames::ResetResumePointResult resetSelectedResumePoint();
    int gameProgressSelection() const;
    KiddosGames::ProgressMode selectedGameProgressMode() const;
    const std::string& selectedProgressGameName() const;
    bool toggleEasyMode();
    bool easyMode() const;
    bool openGameAssistance();
    void cycleAssistanceFilter(int direction);
    void moveAssistanceSelection(int delta);
    bool toggleSelectedCheat();
    bool assistanceAvailable() const;
    KiddosGames::AssistanceFilter assistanceFilter() const;
    const std::vector<KiddosGames::CheatOption>& assistanceCheats() const;
    int assistanceSelection() const;
    int assistanceScroll() const;

    const KiddosLibrary::Slots& slots() const;
    const std::vector<KiddosLibrary::Item>& items() const;
    KiddosLibrary::Category category() const;
    int slotSelection() const;
    int librarySelection() const;
    int libraryScroll() const;
    int approvedOrder(const KiddosLibrary::Item& item) const;
    KiddosLibrary::PlayMode playMode() const;
    KiddosLibrary::PlayMode playModeFor(
        KiddosLibrary::Category category) const;
    bool ready() const;

    const char* categoryName() const;
    std::string itemReference(const KiddosLibrary::Item& item) const;

private:
    KiddosLibrary::Slots slots_{};
    KiddosLibrary::Experience experience_{};
    const std::filesystem::path slotsPath_ =
        "/storage/.config/kiddos/slots.conf";
    const std::filesystem::path experiencePath_ =
        "/storage/.config/kiddos/experience.conf";
    const std::filesystem::path romRoot_ = "/storage/roms";

    bool ready_ = false;
    int menuSelection_ = 0;
    KiddosLibrary::Category category_ = KiddosLibrary::Category::Games;
    int slotSelection_ = 0;
    int librarySelection_ = 0;
    int libraryScroll_ = 0;
    std::vector<KiddosLibrary::Item> items_;
    KiddosGames::ProgressStore progressStore_;
    KiddosGames::GameAssistanceStore assistanceStore_;
    std::filesystem::path progressGamePath_;
    std::filesystem::path progressGameCore_;
    std::string progressGameName_;
    int progressSelection_ = 0;
    KiddosGames::ProgressMode progressMode_ = KiddosGames::ProgressMode::Resume;
    KiddosGames::AssistanceFilter assistanceFilter_ =
        KiddosGames::AssistanceFilter::Recommended;
    std::vector<KiddosGames::CheatOption> assistanceCheats_;
    int assistanceSelection_ = 0;
    int assistanceScroll_ = 0;
    bool assistanceAvailable_ = false;
    int audioMaximum_ = 40;
    bool audioSettingsReady_ = true;

    bool persistSlots();
    bool persistExperience();
    void rebuildItems();
};
