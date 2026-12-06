// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../services/LibraryData.hpp"
#include "../services/GameProgressStore.hpp"
#include "../services/GameAssistanceStore.hpp"
#include "../services/GameVisualStyleStore.hpp"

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
    enum class ApprovalFilter { All, Approved, Hidden };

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
    void moveLibrary(int delta);

    bool assignSelected();
    bool clearSelectedSlot();
    bool togglePlayMode();
    void cycleApprovalFilter(int direction);
    void cyclePlatformFilter(int direction);
    ApprovalFilter approvalFilter() const;
    std::string approvalFilterName() const;
    std::string platformFilterName() const;
    bool itemApproved(const KiddosLibrary::Item& item) const;
    bool bulkSetVisible(bool approved);
    void cycleBulkAction();
    bool bulkActionApproves() const;
    bool toggleItemOrder();
    KiddosLibrary::ItemOrder itemOrder() const;
    bool openOrderEditor();
    void moveOrderSelection(int delta);
    bool toggleOrderMove();
    bool cancelOrderMove();
    int orderSelection() const;
    int orderScroll() const;
    bool orderMovePending() const;
    const std::vector<KiddosLibrary::Item>& orderItems() const;
    int visibleItemCount() const;
    std::string selectedItemName() const;
    bool toggleMusicShuffle();
    bool toggleMusicRepeatPlaylist();
    bool moveApprovedItem(int direction);
    bool musicShuffle() const;
    bool musicRepeatPlaylist() const;
    int libraryItemOffset() const;
    int audioMaximum() const;
    bool adjustAudioMaximum(int direction);
    int themeIndex() const;
    bool setThemeIndex(int themeIndex);
    int brightnessMaximum() const;
    bool adjustBrightnessMaximum(int direction);
    int deviceSettingSelection() const;
    void setDeviceSettingSelection(int selection);
    bool openGameProgress();
    void moveGameProgressSelection(int delta);
    bool applyGameProgressSelection();
    KiddosGames::ResetResumePointResult resetSelectedResumePoint();
    int gameProgressSelection() const;
    KiddosGames::ProgressMode selectedGameProgressMode() const;
    KiddosGames::VisualStyle selectedGameVisualStyle() const;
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
    int libraryScroll_ = 0;
    std::vector<KiddosLibrary::Item> items_;
    std::vector<KiddosLibrary::Item> discoveredItems_;
    ApprovalFilter approvalFilter_ = ApprovalFilter::All;
    std::vector<std::string> platformFilters_;
    int platformFilter_ = 0;
    std::vector<KiddosLibrary::Item> orderItems_;
    std::vector<std::string> orderOriginal_;
    std::vector<std::string> orderBaseline_;
    int orderSelection_ = 0;
    int orderScroll_ = 0;
    bool orderMovePending_ = false;
    bool bulkActionApproves_ = true;
    KiddosGames::ProgressStore progressStore_;
    KiddosGames::GameAssistanceStore assistanceStore_;
    KiddosGames::GameVisualStyleStore visualStyleStore_;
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
    int audioMaximum_ = 40;
    bool audioSettingsReady_ = true;
    int brightnessMaximum_ = 100;
    bool brightnessSettingsReady_ = true;
    int deviceSettingSelection_ = 0;
    int themeIndex_ = 0;

    bool persistSlots();
    bool persistExperience();
    void rebuildItems();
};
