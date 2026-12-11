// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../services/LibraryData.hpp"
#include "../services/GameProgressStore.hpp"
#include "../services/GameAssistanceStore.hpp"
#include "../services/GameVisualStyleStore.hpp"
#include "../services/GameDisplayProfileStore.hpp"
#include "../services/MediaDisplayProfileStore.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

class ParentCenterController {
public:
    enum class MenuAction {
        OpenLibrary, OpenWifi, OpenAudio, OpenAppearance,
        OpenDeviceInfo, ChangePin
    };
    enum class ItemListPurpose { DirectAssignment, GameSettings };

    int menuSelection() const;
    void setMenuSelection(int selection);
    void moveMenuSelection(int delta);
    MenuAction selectedMenuAction() const;
    KiddosLibrary::Category selectedCategory() const;

    explicit ParentCenterController(
        std::filesystem::path romRoot = "/storage/roms",
        std::filesystem::path configRoot = "/storage/.config/kiddos",
        std::vector<std::filesystem::path> coreRoots = {});

    bool initialize();
    void openCategory(KiddosLibrary::Category category);
    void openLibrary();
    void moveSlot(int rowDelta, int columnDelta);
    int slotSelection() const;
    int categoryMenuRowCount() const;
    void moveLibrary(int delta);
    int librarySelection() const;
    std::string directAssignmentName() const;
    bool togglePlayMode();
    bool toggleEasyMode();
    bool easyMode() const;
    std::vector<std::string> systemVisualStyleRows() const;
    bool openGameDisplaySettings();
    void moveGameDisplayPlatform(int delta);
    bool selectGameDisplayPlatform();
    void moveGameDisplaySelection(int delta);
    bool adjustGameDisplaySetting(int direction);
    bool gameDisplayEditing() const;
    int gameDisplayPlatformSelection() const;
    int gameDisplaySettingSelection() const;
    const KiddosGames::GameDisplayProfile& gameDisplayProfile() const;
    const KiddosGames::GameDisplayPlatform* selectedGameDisplayPlatform() const;
    std::size_t gameDisplayPlatformCount() const;
    bool backGameDisplayLevel();
    bool openMediaDisplaySettings(KiddosLibrary::Category category);
    KiddosLibrary::Category mediaDisplayCategory() const;
    KiddosDisplay::Scaling mediaDisplayScaling() const;
    bool adjustMediaDisplayScaling(int direction);

    bool openDirectItemPicker();
    bool openGameList();
    ItemListPurpose itemListPurpose() const;
    void moveItemList(int delta);
    int itemListSelection() const;
    int itemListScroll() const;
    bool assignSelectedItem();
    bool openGameProgress();
    const std::vector<KiddosLibrary::Item>& items() const;
    KiddosLibrary::Category category() const;
    KiddosLibrary::PlayMode playMode() const;
    KiddosLibrary::PlayMode playModeFor(
        KiddosLibrary::Category category) const;
    const KiddosLibrary::Slots& slots() const;
    std::string itemReference(const KiddosLibrary::Item& item) const;
    bool ready() const;
    const char* categoryName() const;

    bool openOrderEditor();
    void moveOrderSelection(int delta);
    bool toggleOrderMove();
    bool cancelOrderMove();
    int orderSelection() const;
    int orderScroll() const;
    bool orderMovePending() const;
    const std::vector<KiddosLibrary::Item>& orderItems() const;

    bool toggleMusicShuffle();
    bool musicShuffle() const;

    int audioMaximum() const;
    bool adjustAudioMaximum(int direction);
    int brightnessMaximum() const;
    bool adjustBrightnessMaximum(int direction);
    int deviceSettingSelection() const;
    void setDeviceSettingSelection(int selection);
    int themeIndex() const;
    bool setThemeIndex(int themeIndex);

    void moveGameProgressSelection(int delta);
    bool applyGameProgressSelection();
    KiddosGames::ResetResumePointResult resetSelectedResumePoint();
    int gameProgressSelection() const;
    KiddosGames::ProgressMode selectedGameProgressMode() const;
    KiddosGames::VisualStyle selectedGameVisualStyle() const;
    const std::string& selectedProgressGameName() const;
    bool openGameAssistance();
    void cycleAssistanceFilter(int direction);
    void moveAssistanceSelection(int delta);
    bool toggleSelectedAssistance();
    bool assistanceAvailable() const;
    bool assistanceGameEnabled() const;
    KiddosGames::AssistanceFilter assistanceFilter() const;
    const std::vector<KiddosGames::CheatOption>& assistanceCheats() const;
    int assistanceSelection() const;
    int assistanceScroll() const;

private:
    KiddosLibrary::Slots slots_{};
    KiddosLibrary::Experience experience_{};
    std::filesystem::path slotsPath_;
    std::filesystem::path experiencePath_;
    std::filesystem::path romRoot_;
    std::filesystem::path configRoot_;
    std::vector<std::filesystem::path> coreRoots_;
    bool ready_ = false;
    int menuSelection_ = 0;
    KiddosLibrary::Category category_ = KiddosLibrary::Category::Games;
    int slotSelection_ = 0;
    int librarySelection_ = 0;
    int itemSelection_ = 0;
    int itemScroll_ = 0;
    ItemListPurpose itemListPurpose_ = ItemListPurpose::DirectAssignment;
    std::vector<KiddosLibrary::Item> items_;
    std::vector<KiddosLibrary::Item> discoveredItems_;
    std::vector<KiddosLibrary::Item> orderItems_;
    std::vector<std::string> orderBaseline_;
    std::string orderPickedReference_;
    int orderPickedIndex_ = 0;
    int orderSelection_ = 0;
    int orderScroll_ = 0;
    bool orderMovePending_ = false;
    KiddosGames::ProgressStore progressStore_;
    KiddosGames::GameAssistanceStore assistanceStore_;
    KiddosGames::GameVisualStyleStore visualStyleStore_;
    KiddosGames::GameDisplayProfileStore gameDisplayProfileStore_;
    KiddosServices::MediaDisplayProfileStore mediaDisplayProfileStore_;
    std::filesystem::path progressGamePath_;
    std::filesystem::path progressGameCore_;
    std::string progressGameName_;
    int progressSelection_ = 0;
    KiddosGames::ProgressMode progressMode_ = KiddosGames::ProgressMode::Resume;
    KiddosGames::VisualStyle visualStyle_ =
        KiddosGames::VisualStyle::UseSystemDefault;
    KiddosGames::AssistanceFilter assistanceFilter_ =
        KiddosGames::AssistanceFilter::Recommended;
    std::vector<KiddosGames::CheatOption> assistanceCheats_;
    int assistanceSelection_ = 0;
    int assistanceScroll_ = 0;
    bool assistanceAvailable_ = false;
    bool assistanceGameEnabled_ = true;
    int audioMaximum_ = 40;
    bool audioSettingsReady_ = true;
    int brightnessMaximum_ = 100;
    bool brightnessSettingsReady_ = true;
    int deviceSettingSelection_ = 0;
    int themeIndex_ = 0;
    int gameDisplayPlatformSelection_ = 0;
    int gameDisplaySettingSelection_ = 0;
    bool gameDisplayEditing_ = false;
    KiddosGames::GameDisplayProfile gameDisplayProfile_{};
    KiddosLibrary::Category mediaDisplayCategory_ =
        KiddosLibrary::Category::Movies;
    KiddosDisplay::Scaling mediaDisplayScaling_ = KiddosDisplay::Scaling::Fit;

    bool persistSlots();
    bool persistExperience();
    void rebuildItems();
};
