// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "ParentCenter.hpp"

#include "../services/GamePlatform.hpp"
#include "../services/HardwareServiceClient.hpp"
#include "../services/GameProgressTrace.hpp"
#include "../services/ThemeSettingsStore.hpp"
#include "../../shared/AudioPolicy.hpp"
#include "../../shared/AudioSettingsStore.hpp"
#include "../../hardware-service/BrightnessLimitStore.hpp"

#include <algorithm>
#include <cstdio>
#include <system_error>
#include <utility>

ParentCenterController::ParentCenterController(
    std::filesystem::path romRoot, std::filesystem::path configRoot,
    std::vector<std::filesystem::path> coreRoots)
    : slotsPath_(configRoot / "slots.conf"),
      experiencePath_(configRoot / "experience.conf"),
      romRoot_(std::move(romRoot)), configRoot_(std::move(configRoot)),
      coreRoots_(std::move(coreRoots)),
      progressStore_(configRoot_ / "game-progress", romRoot_,
          "/storage/.config/retroarch/retroarch.cfg", "/usr/lib/libretro"),
      assistanceStore_(configRoot_ / "game-assistance",
          romRoot_ / ".kiddos/cheat-data", romRoot_),
      visualStyleStore_(configRoot_ / "game-visual-styles.conf") {
    if (coreRoots_.empty())
        coreRoots_ = {"/storage/cores", "/usr/lib/libretro"};
}

int ParentCenterController::menuSelection() const {
    return menuSelection_;
}

void ParentCenterController::setMenuSelection(int selection) {
    menuSelection_ = std::clamp(selection, 0, 8);
}

void ParentCenterController::moveMenuSelection(int delta) {
    menuSelection_ = (menuSelection_ + delta + 9) % 9;
}

ParentCenterController::MenuAction
ParentCenterController::selectedMenuAction() const {
    if (menuSelection_ <= 3)
        return MenuAction::OpenLibrary;
    if (menuSelection_ == 4)
        return MenuAction::OpenWifi;
    if (menuSelection_ == 5)
        return MenuAction::OpenAudio;
    if (menuSelection_ == 6)
        return MenuAction::OpenAppearance;
    if (menuSelection_ == 7)
        return MenuAction::ChangePin;
    return MenuAction::OpenDeviceInfo;
}

KiddosLibrary::Category ParentCenterController::selectedCategory() const {
    return static_cast<KiddosLibrary::Category>(menuSelection_);
}

bool ParentCenterController::initialize() {
    std::error_code error;
    bool slotsReady = false;
    if (std::filesystem::exists(slotsPath_, error)) {
        slotsReady = !error && KiddosLibrary::loadSlots(slotsPath_, slots_);
    } else if (!error) {
        slotsReady = KiddosLibrary::saveSlots(slotsPath_, slots_);
    }

    const bool experienceReady = slotsReady &&
        KiddosLibrary::loadOrMigrateExperience(
            experiencePath_, slots_, experience_);
    ready_ = slotsReady && experienceReady;

    KiddosAudio::Settings audioSettings;
    KiddosAudio::SettingsStore store((configRoot_ / "audio.conf").string());
    if (store.load(audioSettings)) {
        audioMaximum_ = audioSettings.maximum;
        audioSettingsReady_ = true;
    } else {
        std::error_code audioError;
        if (!std::filesystem::exists(configRoot_ / "audio.conf",
                                     audioError) && !audioError) {
            audioSettings = KiddosAudio::Settings{};
            audioSettingsReady_ = store.ensure(audioSettings);
            audioMaximum_ = audioSettings.maximum;
        } else {
            audioSettingsReady_ = false;
        }
    }
    kiddos::BrightnessLimitStore brightnessStore(
        (configRoot_ / "brightness-limit.conf").string());
    brightnessSettingsReady_ =
        brightnessStore.loadOrDefault(brightnessMaximum_);
    ThemeSettingsStore themeStore(configRoot_ / "theme.conf");
    if (!themeStore.loadOrDefault(themeIndex_))
        themeIndex_ = 0;
    return ready_;
}

void ParentCenterController::openCategory(KiddosLibrary::Category category) {
    category_ = category;
    approvalFilter_ = ApprovalFilter::All;
    platformFilter_ = 0;
    platformFilters_.clear();
    slotSelection_ = 0;
    rebuildItems();
    librarySelection_ = 0;
    libraryScroll_ = 0;
}

void ParentCenterController::openLibrary() {
    librarySelection_ = 0;
    libraryScroll_ = 0;
}

void ParentCenterController::moveSlot(int rowDelta, int columnDelta) {
    int row = slotSelection_ / 2;
    int column = slotSelection_ % 2;
    row = std::clamp(row + rowDelta, 0, 1);
    column = std::clamp(column + columnDelta, 0, 1);
    slotSelection_ = row * 2 + column;
}

void ParentCenterController::moveLibrary(int delta) {
    const int offset = libraryItemOffset();
    const int visibleRows = 3;
    const int total = static_cast<int>(items_.size()) + offset;
    librarySelection_ = std::clamp(librarySelection_ + delta, 0, total - 1);

    if (librarySelection_ < offset) {
        libraryScroll_ = 0;
        return;
    }

    const int selectedItem = librarySelection_ - offset;
    if (selectedItem < libraryScroll_)
        libraryScroll_ = selectedItem;
    if (selectedItem >= libraryScroll_ + visibleRows)
        libraryScroll_ = selectedItem - visibleRows + 1;
}

bool ParentCenterController::assignSelected() {
    const int offset = libraryItemOffset();
    if (!ready_ || librarySelection_ < offset)
        return false;

    const auto index = static_cast<std::size_t>(librarySelection_ - offset);
    if (index >= items_.size())
        return false;

    const std::string reference = itemReference(items_[index]);
    const auto previous = experience_;
    const auto categoryIndex = static_cast<std::size_t>(category_);
    auto& contentApproved = experience_.contentApproved[categoryIndex];
    auto& approved = experience_.approvedItems[categoryIndex];
    const bool wasApproved = std::find(contentApproved.begin(),
        contentApproved.end(), reference) != contentApproved.end();

    if (playMode() == KiddosLibrary::PlayMode::Direct) {
        const auto previousSlots = slots_;
        if (!wasApproved) contentApproved.push_back(reference);
        if (std::find(approved.begin(), approved.end(), reference) ==
            approved.end())
            approved.push_back(reference);
        if (!persistExperience()) {
            experience_ = previous;
            return false;
        }
        if (!KiddosLibrary::assign(slots_, category_, 0, reference) ||
            !persistSlots()) {
            slots_ = previousSlots;
            experience_ = previous;
            (void)persistExperience();
            return false;
        }
    } else {
        if (std::find(slots_[categoryIndex].begin(),
                      slots_[categoryIndex].end(), reference) !=
            slots_[categoryIndex].end())
            return false;
        if (wasApproved) {
            contentApproved.erase(std::remove(contentApproved.begin(),
                contentApproved.end(), reference), contentApproved.end());
            approved.erase(std::remove(approved.begin(), approved.end(),
                reference), approved.end());
        } else {
            contentApproved.push_back(reference);
            approved.push_back(reference);
        }
        if (!persistExperience()) {
            experience_ = previous;
            return false;
        }
    }

    rebuildItems();
    const auto selected = std::find_if(items_.begin(), items_.end(),
        [&](const KiddosLibrary::Item& item) {
            return itemReference(item) == reference;
        });
    if (selected != items_.end())
        librarySelection_ = offset + static_cast<int>(selected - items_.begin());
    return true;
}

bool ParentCenterController::clearSelectedSlot() {
    if (!ready_)
        return false;

    if (playMode() == KiddosLibrary::PlayMode::Direct) {
        return KiddosLibrary::clear(slots_, category_, 0) && persistSlots();
    }

    const auto previous = experience_;
    const auto categoryIndex = static_cast<std::size_t>(category_);
    experience_.approvedItems[categoryIndex].clear();
    auto& contentApproved = experience_.contentApproved[categoryIndex];
    contentApproved.erase(std::remove_if(contentApproved.begin(),
        contentApproved.end(), [&](const std::string& reference) {
            return std::find(slots_[categoryIndex].begin(),
                             slots_[categoryIndex].end(), reference) ==
                   slots_[categoryIndex].end();
        }), contentApproved.end());
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    librarySelection_ = 0;
    libraryScroll_ = 0;
    return true;
}

bool ParentCenterController::togglePlayMode() {
    if (!ready_) return false;
    const auto index = static_cast<std::size_t>(category_);
    const auto previous = experience_;
    experience_.modes[index] =
        experience_.modes[index] == KiddosLibrary::PlayMode::Direct
            ? KiddosLibrary::PlayMode::Choose
            : KiddosLibrary::PlayMode::Direct;
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    librarySelection_ = 0;
    libraryScroll_ = 0;
    return true;
}

void ParentCenterController::cycleApprovalFilter(int direction) {
    if (direction == 0) return;
    const int count = 3;
    int value = static_cast<int>(approvalFilter_);
    value = (value + (direction > 0 ? 1 : count - 1)) % count;
    approvalFilter_ = static_cast<ApprovalFilter>(value);
    librarySelection_ = std::clamp(librarySelection_, 0,
        static_cast<int>(items_.size()) + libraryItemOffset() - 1);
    libraryScroll_ = 0;
    rebuildItems();
}

void ParentCenterController::cyclePlatformFilter(int direction) {
    if (direction == 0 || category_ != KiddosLibrary::Category::Games ||
        platformFilters_.empty()) return;
    const int count = static_cast<int>(platformFilters_.size());
    platformFilter_ = (platformFilter_ +
        (direction > 0 ? 1 : count - 1)) % count;
    libraryScroll_ = 0;
    rebuildItems();
}

ParentCenterController::ApprovalFilter
ParentCenterController::approvalFilter() const { return approvalFilter_; }

std::string ParentCenterController::approvalFilterName() const {
    switch (approvalFilter_) {
        case ApprovalFilter::All: return "ALL";
        case ApprovalFilter::Approved: return "APPROVED";
        case ApprovalFilter::Hidden: return "HIDDEN";
    }
    return "ALL";
}

std::string ParentCenterController::platformFilterName() const {
    if (category_ != KiddosLibrary::Category::Games || platformFilters_.empty())
        return "ALL PLATFORMS";
    const auto index = std::clamp(platformFilter_, 0,
        static_cast<int>(platformFilters_.size()) - 1);
    if (index == 0) return "ALL PLATFORMS";
    const auto* platform = KiddosGames::platformForDirectory(
        platformFilters_[static_cast<std::size_t>(index)]);
    return platform ? platform->title :
        platformFilters_[static_cast<std::size_t>(index)];
}

bool ParentCenterController::itemApproved(
    const KiddosLibrary::Item& item) const {
    const auto& approved = experience_.contentApproved[
        static_cast<std::size_t>(category_)];
    const auto reference = itemReference(item);
    return std::find(approved.begin(), approved.end(), reference) !=
           approved.end();
}

bool ParentCenterController::bulkSetVisible(bool approved) {
    if (!ready_) return false;
    const auto categoryIndex = static_cast<std::size_t>(category_);
    auto& contentApproved = experience_.contentApproved[categoryIndex];
    auto& collection = experience_.approvedItems[categoryIndex];
    const auto previous = experience_;
    if (!approved) {
        for (const auto& item : items_) {
            const auto reference = itemReference(item);
            if (std::find(contentApproved.begin(), contentApproved.end(),
                          reference) != contentApproved.end() &&
                std::find(slots_[categoryIndex].begin(),
                          slots_[categoryIndex].end(), reference) !=
                    slots_[categoryIndex].end())
                return false;
        }
    }
    for (const auto& item : items_) {
        const auto reference = itemReference(item);
        const bool current = std::find(contentApproved.begin(),
            contentApproved.end(), reference) != contentApproved.end();
        if (current == approved) continue;
        if (approved) {
            contentApproved.push_back(reference);
            if (std::find(collection.begin(), collection.end(), reference) ==
                    collection.end())
                collection.push_back(reference);
        } else {
            contentApproved.erase(std::remove(contentApproved.begin(),
                contentApproved.end(), reference), contentApproved.end());
            collection.erase(std::remove(collection.begin(), collection.end(),
                reference), collection.end());
        }
    }
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    return true;
}

void ParentCenterController::cycleBulkAction() {
    bulkActionApproves_ = !bulkActionApproves_;
}

bool ParentCenterController::bulkActionApproves() const {
    return bulkActionApproves_;
}

bool ParentCenterController::toggleItemOrder() {
    if (!ready_) return false;
    auto& order = experience_.itemOrder[static_cast<std::size_t>(category_)];
    const auto previous = experience_;
    order = order == KiddosLibrary::ItemOrder::Alphabetical
        ? KiddosLibrary::ItemOrder::Manual
        : KiddosLibrary::ItemOrder::Alphabetical;
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    return true;
}

KiddosLibrary::ItemOrder ParentCenterController::itemOrder() const {
    return experience_.itemOrder[static_cast<std::size_t>(category_)];
}

bool ParentCenterController::openOrderEditor() {
    orderItems_.clear();
    orderOriginal_ = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    const auto& approved = orderOriginal_;
    for (const auto& reference : approved) {
        const auto found = std::find_if(discoveredItems_.begin(),
            discoveredItems_.end(), [&](const auto& item) {
                return itemReference(item) == reference;
            });
        if (found != discoveredItems_.end()) orderItems_.push_back(*found);
    }
    if (itemOrder() == KiddosLibrary::ItemOrder::Alphabetical)
        std::sort(orderItems_.begin(), orderItems_.end(),
            [](const auto& left, const auto& right) {
                return left.title < right.title;
            });
    orderBaseline_.clear();
    for (const auto& item : orderItems_)
        orderBaseline_.push_back(itemReference(item));
    orderSelection_ = 0;
    orderScroll_ = 0;
    orderMovePending_ = false;
    return true;
}

void ParentCenterController::moveOrderSelection(int delta) {
    if (orderItems_.empty() || delta == 0) return;
    const int previous = orderSelection_;
    if (orderMovePending_) {
        const int next = std::clamp(orderSelection_ + delta, 0,
            static_cast<int>(orderItems_.size()) - 1);
        if (next != orderSelection_)
            std::swap(orderItems_[static_cast<std::size_t>(next)],
                      orderItems_[static_cast<std::size_t>(orderSelection_)]);
        orderSelection_ = next;
    } else {
        orderSelection_ = std::clamp(orderSelection_ + delta, 0,
            static_cast<int>(orderItems_.size()) - 1);
    }
    if (orderSelection_ < orderScroll_) orderScroll_ = orderSelection_;
    if (orderSelection_ >= orderScroll_ + 5) orderScroll_ = orderSelection_ - 4;
    (void)previous;
}

bool ParentCenterController::toggleOrderMove() {
    if (orderItems_.empty()) return false;
    if (!orderMovePending_) {
        orderMovePending_ = true;
        return true;
    }
    KiddosLibrary::Experience previous = experience_;
    auto& approved = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    approved.clear();
    for (const auto& item : orderItems_) approved.push_back(itemReference(item));
    for (const auto& reference : orderOriginal_)
        if (std::find(approved.begin(), approved.end(), reference) ==
            approved.end())
            approved.push_back(reference);
    experience_.itemOrder[static_cast<std::size_t>(category_)] =
        KiddosLibrary::ItemOrder::Manual;
    if (!persistExperience()) {
        experience_ = std::move(previous);
        return false;
    }
    orderOriginal_ = approved;
    orderBaseline_.clear();
    for (const auto& item : orderItems_)
        orderBaseline_.push_back(itemReference(item));
    orderMovePending_ = false;
    rebuildItems();
    return true;
}

bool ParentCenterController::cancelOrderMove() {
    if (!orderMovePending_) return false;
    orderItems_.clear();
    for (const auto& reference : orderBaseline_) {
        const auto found = std::find_if(discoveredItems_.begin(),
            discoveredItems_.end(), [&](const auto& item) {
                return itemReference(item) == reference;
            });
        if (found != discoveredItems_.end()) orderItems_.push_back(*found);
    }
    orderSelection_ = std::clamp(orderSelection_, 0,
        std::max(0, static_cast<int>(orderItems_.size()) - 1));
    orderMovePending_ = false;
    return true;
}

int ParentCenterController::orderSelection() const { return orderSelection_; }
int ParentCenterController::orderScroll() const { return orderScroll_; }
bool ParentCenterController::orderMovePending() const { return orderMovePending_; }
const std::vector<KiddosLibrary::Item>&
ParentCenterController::orderItems() const { return orderItems_; }
int ParentCenterController::visibleItemCount() const {
    return static_cast<int>(items_.size());
}
std::string ParentCenterController::selectedItemName() const {
    if (librarySelection_ < libraryItemOffset()) return {};
    const int index = librarySelection_ - libraryItemOffset();
    return index >= 0 && index < static_cast<int>(items_.size())
        ? items_[static_cast<std::size_t>(index)].title : std::string{};
}

bool ParentCenterController::toggleMusicShuffle() {
    if (!ready_ || category_ != KiddosLibrary::Category::Music) return false;
    const auto previous = experience_;
    experience_.musicShuffle = !experience_.musicShuffle;
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    return true;
}

bool ParentCenterController::toggleMusicRepeatPlaylist() {
    if (!ready_ || category_ != KiddosLibrary::Category::Music) return false;
    const auto previous = experience_;
    experience_.musicRepeatPlaylist = !experience_.musicRepeatPlaylist;
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    return true;
}

bool ParentCenterController::moveApprovedItem(int direction) {
    if (!ready_ || playMode() != KiddosLibrary::PlayMode::Choose ||
        direction == 0 || librarySelection_ < libraryItemOffset())
        return false;

    const auto itemIndex = static_cast<std::size_t>(
        librarySelection_ - libraryItemOffset());
    if (itemIndex >= items_.size()) return false;
    const std::string reference = itemReference(items_[itemIndex]);
    auto& approved = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    const auto current = std::find(approved.begin(), approved.end(), reference);
    if (current == approved.end()) return false;
    const auto currentIndex = static_cast<std::size_t>(current - approved.begin());
    const auto targetIndex = direction < 0
        ? (currentIndex == 0 ? 0 : currentIndex - 1)
        : std::min(currentIndex + 1, approved.size() - 1);
    if (targetIndex == currentIndex) return false;

    const auto previous = experience_;
    std::swap(approved[currentIndex], approved[targetIndex]);
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    librarySelection_ = libraryItemOffset() + static_cast<int>(targetIndex);
    if (static_cast<int>(targetIndex) < libraryScroll_)
        libraryScroll_ = static_cast<int>(targetIndex);
    const int visibleRows = 3;
    if (static_cast<int>(targetIndex) >= libraryScroll_ + visibleRows)
        libraryScroll_ = static_cast<int>(targetIndex) - visibleRows + 1;
    return true;
}

int ParentCenterController::audioMaximum() const {
    return audioMaximum_;
}

bool ParentCenterController::adjustAudioMaximum(int direction) {
    if (!audioSettingsReady_ || direction == 0)
        return false;

    const int next = std::clamp(audioMaximum_ +
        (direction > 0 ? KiddosAudio::kLogicalVolumeStep
                       : -KiddosAudio::kLogicalVolumeStep),
        0, KiddosAudio::kLogicalVolumeMax);
    if (next == audioMaximum_)
        return false;

    KiddosAudio::SettingsStore store((configRoot_ / "audio.conf").string());
    KiddosAudio::Settings updated;
    if (!store.setMaximum(next, updated)) {
        audioSettingsReady_ = false;
        return false;
    }

    audioMaximum_ = updated.maximum;
    KiddosServices::HardwareServiceClient().reloadAudioSettings();
    return true;
}

int ParentCenterController::themeIndex() const { return themeIndex_; }

bool ParentCenterController::setThemeIndex(int themeIndex) {
    if (themeIndex < 0 || themeIndex > 7) return false;
    ThemeSettingsStore store(configRoot_ / "theme.conf");
    if (!store.save(themeIndex)) return false;
    themeIndex_ = themeIndex;
    return true;
}

int ParentCenterController::brightnessMaximum() const {
    return brightnessMaximum_;
}

bool ParentCenterController::adjustBrightnessMaximum(int direction) {
    if (!brightnessSettingsReady_ || direction == 0) return false;
    const int next = std::clamp(brightnessMaximum_ +
        (direction > 0 ? 10 : -10), 10, 100);
    if (next == brightnessMaximum_) return false;
    kiddos::BrightnessLimitStore store(
        (configRoot_ / "brightness-limit.conf").string());
    if (!store.save(next)) {
        brightnessSettingsReady_ = false;
        return false;
    }
    brightnessMaximum_ = next;
    KiddosServices::HardwareServiceClient().reloadBrightnessSettings();
    return true;
}

int ParentCenterController::deviceSettingSelection() const {
    return deviceSettingSelection_;
}

void ParentCenterController::setDeviceSettingSelection(int selection) {
    deviceSettingSelection_ = std::clamp(selection, 0, 1);
}

bool ParentCenterController::openGameProgress() {
    const int offset = libraryItemOffset();
    if (!ready_ || category_ != KiddosLibrary::Category::Games ||
        librarySelection_ < offset)
        return false;
    const auto index = static_cast<std::size_t>(librarySelection_ - offset);
    if (index >= items_.size() || items_[index].platform.empty())
        return false;
    progressGamePath_ = items_[index].path;
    progressGameCore_ = KiddosGames::installedCore(
        coreRoots_, items_[index].platform);
    progressGameName_ = items_[index].title;
    progressMode_ = progressStore_.modeFor(progressGamePath_);
    if (!visualStyleStore_.overrideForGame(itemReference(items_[index]),
                                    visualStyle_))
        visualStyle_ = KiddosGames::VisualStyle::UseSystemDefault;
    progressSelection_ = progressMode_ == KiddosGames::ProgressMode::Resume
        ? 0 : 1;
    if (KiddosGames::ProgressTrace::enabled()) {
        const auto baseState = progressStore_.retroArchStatePathFor(
            progressGamePath_, progressGameCore_);
        std::fprintf(stderr,
            "KiddOS progress trace: Parent Center game name=\"%s\" "
            "rom=\"%s\" core=\"%s\" mode=%s state_base=\"%s\"\n",
            progressGameName_.c_str(), progressGamePath_.c_str(),
            progressGameCore_.c_str(),
            progressMode_ == KiddosGames::ProgressMode::FreshStart
                ? "fresh-start" : "resume",
            baseState.c_str());
    }
    return true;
}

void ParentCenterController::moveGameProgressSelection(int delta) {
    progressSelection_ = std::clamp(progressSelection_ + delta, 0, 5);
}

bool ParentCenterController::applyGameProgressSelection() {
    if (progressGamePath_.empty()) return false;
    if (progressSelection_ == 3) return toggleEasyMode();
    if (progressSelection_ == 5) {
        const auto next = visualStyle_ ==
                KiddosGames::VisualStyle::UseSystemDefault
            ? KiddosGames::VisualStyle::Original
            : KiddosGames::VisualStyle::UseSystemDefault;
        if (!visualStyleStore_.setOverrideForGame(
                std::filesystem::path(progressGamePath_)
                    .lexically_relative(romRoot_).generic_string(), next))
            return false;
        visualStyle_ = next;
        return true;
    }
    if (progressSelection_ >= 2) return false;
    const auto mode = progressSelection_ == 0
        ? KiddosGames::ProgressMode::Resume
        : KiddosGames::ProgressMode::FreshStart;
    if (!progressStore_.setMode(progressGamePath_, mode)) return false;
    progressMode_ = mode;
    return true;
}

KiddosGames::ResetResumePointResult
ParentCenterController::resetSelectedResumePoint() {
    if (progressGamePath_.empty() || progressGameCore_.empty())
        return KiddosGames::ResetResumePointResult::Failed;
    const auto result = progressStore_.resetAutomaticResumePoint(
        progressGamePath_, progressGameCore_);
    if (KiddosGames::ProgressTrace::enabled()) {
        std::fprintf(stderr,
            "KiddOS progress trace: Parent Center reset name=\"%s\" "
            "rom=\"%s\" result=%s\n",
            progressGameName_.c_str(), progressGamePath_.c_str(),
            result == KiddosGames::ResetResumePointResult::Removed
                ? "removed"
                : result == KiddosGames::ResetResumePointResult::AlreadyClear
                    ? "already-clear" : "failure");
    }
    return result;
}

int ParentCenterController::gameProgressSelection() const {
    return progressSelection_;
}

KiddosGames::ProgressMode
ParentCenterController::selectedGameProgressMode() const {
    return progressMode_;
}

KiddosGames::VisualStyle
ParentCenterController::selectedGameVisualStyle() const {
    return visualStyle_;
}

const std::string& ParentCenterController::selectedProgressGameName() const {
    return progressGameName_;
}

bool ParentCenterController::toggleEasyMode() {
    return assistanceStore_.toggleEasyMode();
}

bool ParentCenterController::easyMode() const {
    return assistanceStore_.easyMode();
}

bool ParentCenterController::openGameAssistance() {
    if (progressGamePath_.empty()) return false;
    KiddosGames::AssistanceGame game;
    assistanceAvailable_ =
        assistanceStore_.gameForRom(progressGamePath_, game);
    assistanceFilter_ = KiddosGames::AssistanceFilter::Recommended;
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    if (assistanceCheats_.empty() && assistanceAvailable()) {
        assistanceFilter_ = KiddosGames::AssistanceFilter::All;
        assistanceCheats_ = assistanceStore_.cheatsForRom(
            progressGamePath_, assistanceFilter_);
    }
    assistanceSelection_ = 0;
    assistanceScroll_ = 0;
    return true;
}

void ParentCenterController::cycleAssistanceFilter(int direction) {
    if (direction == 0) return;
    const int count = 3;
    int filter = static_cast<int>(assistanceFilter_);
    filter = (filter + (direction > 0 ? 1 : count - 1)) % count;
    assistanceFilter_ = static_cast<KiddosGames::AssistanceFilter>(filter);
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    assistanceSelection_ = std::clamp(
        assistanceSelection_, 0,
        std::max(0, static_cast<int>(assistanceCheats_.size()) - 1));
    assistanceScroll_ = std::min(
        assistanceScroll_, std::max(0,
            static_cast<int>(assistanceCheats_.size()) - 6));
}

void ParentCenterController::moveAssistanceSelection(int delta) {
    const int total = static_cast<int>(assistanceCheats_.size());
    assistanceSelection_ = std::clamp(assistanceSelection_ + delta,
                                      0, std::max(0, total - 1));
    if (assistanceSelection_ < assistanceScroll_)
        assistanceScroll_ = assistanceSelection_;
    if (assistanceSelection_ >= assistanceScroll_ + 6)
        assistanceScroll_ = assistanceSelection_ - 5;
}

bool ParentCenterController::toggleSelectedCheat() {
    if (progressGamePath_.empty() || assistanceSelection_ < 0 ||
        static_cast<std::size_t>(assistanceSelection_) >=
            assistanceCheats_.size())
        return false;
    const std::string id = assistanceCheats_[
        static_cast<std::size_t>(assistanceSelection_)].id;
    if (!assistanceStore_.toggleCheat(progressGamePath_, id)) return false;
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    assistanceSelection_ = std::clamp(
        assistanceSelection_, 0,
        std::max(0, static_cast<int>(assistanceCheats_.size()) - 1));
    assistanceScroll_ = std::min(
        assistanceScroll_, std::max(0,
            static_cast<int>(assistanceCheats_.size()) - 6));
    return true;
}

bool ParentCenterController::assistanceAvailable() const {
    return assistanceAvailable_;
}

KiddosGames::AssistanceFilter
ParentCenterController::assistanceFilter() const {
    return assistanceFilter_;
}

const std::vector<KiddosGames::CheatOption>&
ParentCenterController::assistanceCheats() const {
    return assistanceCheats_;
}

int ParentCenterController::assistanceSelection() const {
    return assistanceSelection_;
}

int ParentCenterController::assistanceScroll() const {
    return assistanceScroll_;
}

const KiddosLibrary::Slots& ParentCenterController::slots() const { return slots_; }
const std::vector<KiddosLibrary::Item>& ParentCenterController::items() const { return items_; }
KiddosLibrary::Category ParentCenterController::category() const { return category_; }
int ParentCenterController::slotSelection() const { return slotSelection_; }
int ParentCenterController::librarySelection() const { return librarySelection_; }
int ParentCenterController::libraryScroll() const { return libraryScroll_; }
int ParentCenterController::libraryItemOffset() const {
    return 5;
}
bool ParentCenterController::musicShuffle() const {
    return experience_.musicShuffle;
}
bool ParentCenterController::musicRepeatPlaylist() const {
    return experience_.musicRepeatPlaylist;
}
int ParentCenterController::approvedOrder(
    const KiddosLibrary::Item& item) const {
    const auto& approved = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    const auto found = std::find(approved.begin(), approved.end(),
                                 itemReference(item));
    return found == approved.end() ? 0 :
        static_cast<int>(found - approved.begin()) + 1;
}
KiddosLibrary::PlayMode ParentCenterController::playMode() const {
    return experience_.modes[static_cast<std::size_t>(category_)];
}
KiddosLibrary::PlayMode ParentCenterController::playModeFor(
    KiddosLibrary::Category category) const {
    return experience_.modes[static_cast<std::size_t>(category)];
}
bool ParentCenterController::ready() const { return ready_; }

const char* ParentCenterController::categoryName() const {
    switch (category_) {
        case KiddosLibrary::Category::Games: return "GAMES";
        case KiddosLibrary::Category::Movies: return "MOVIES";
        case KiddosLibrary::Category::Music: return "MUSIC PLAYLISTS";
        case KiddosLibrary::Category::TVShows: return "TV SHOWS";
    }
    return "LIBRARY";
}

std::string ParentCenterController::itemReference(
    const KiddosLibrary::Item& item) const {
    return std::filesystem::path(item.path)
        .lexically_relative(romRoot_).generic_string();
}

bool ParentCenterController::persistSlots() {
    return ready_ && KiddosLibrary::saveSlots(slotsPath_, slots_);
}

bool ParentCenterController::persistExperience() {
    return ready_ &&
        KiddosLibrary::saveExperience(experiencePath_, experience_);
}

void ParentCenterController::rebuildItems() {
    discoveredItems_ =
        KiddosLibrary::discover(romRoot_, category_, coreRoots_);
    std::sort(discoveredItems_.begin(), discoveredItems_.end(),
        [](const auto& left, const auto& right) {
            return left.title < right.title;
        });
    platformFilters_.clear();
    platformFilters_.push_back("*");
    if (category_ == KiddosLibrary::Category::Games) {
        for (const auto& item : discoveredItems_)
            if (std::find(platformFilters_.begin(), platformFilters_.end(),
                          item.platform) == platformFilters_.end())
                platformFilters_.push_back(item.platform);
    }
    platformFilter_ = std::clamp(platformFilter_, 0,
        std::max(0, static_cast<int>(platformFilters_.size()) - 1));

    items_.clear();
    const auto& ordered = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    for (const auto& item : discoveredItems_) {
        if (approvalFilter_ == ApprovalFilter::Approved && !itemApproved(item))
            continue;
        if (approvalFilter_ == ApprovalFilter::Hidden && itemApproved(item))
            continue;
        if (category_ == KiddosLibrary::Category::Games && platformFilter_ > 0 &&
            item.platform != platformFilters_[static_cast<std::size_t>(platformFilter_)])
            continue;
        items_.push_back(item);
    }
    if (itemOrder() == KiddosLibrary::ItemOrder::Manual) {
        std::stable_sort(items_.begin(), items_.end(), [&](const auto& left,
                                                           const auto& right) {
            const auto leftPos = std::find(ordered.begin(), ordered.end(),
                                           itemReference(left));
            const auto rightPos = std::find(ordered.begin(), ordered.end(),
                                            itemReference(right));
            const bool leftApproved = leftPos != ordered.end();
            const bool rightApproved = rightPos != ordered.end();
            if (leftApproved != rightApproved) return leftApproved;
            if (leftApproved) return leftPos < rightPos;
            return left.title < right.title;
        });
    }
    librarySelection_ = std::clamp(
        librarySelection_, 0,
        static_cast<int>(items_.size()) + libraryItemOffset() - 1);
    const int visibleRows = category_ == KiddosLibrary::Category::Music ? 3 : 4;
    libraryScroll_ = std::clamp(
        libraryScroll_, 0, std::max(0, static_cast<int>(items_.size()) - visibleRows));
}
