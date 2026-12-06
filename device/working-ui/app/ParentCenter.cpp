// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "ParentCenter.hpp"

#include "../services/GamePlatform.hpp"
#include "../services/HardwareServiceClient.hpp"
#include "../services/GameProgressTrace.hpp"
#include "../../shared/AudioPolicy.hpp"
#include "../../shared/AudioSettingsStore.hpp"

#include <algorithm>
#include <cstdio>
#include <system_error>

namespace {
const std::vector<std::filesystem::path> kCoreRoots = {
    "/storage/cores", "/usr/lib/libretro"
};
}

ParentCenterController::ParentCenterController() = default;

int ParentCenterController::menuSelection() const {
    return menuSelection_;
}

void ParentCenterController::setMenuSelection(int selection) {
    menuSelection_ = std::clamp(selection, 0, 6);
}

void ParentCenterController::moveMenuSelection(int delta) {
    menuSelection_ = (menuSelection_ + delta + 7) % 7;
}

ParentCenterController::MenuAction
ParentCenterController::selectedMenuAction() const {
    if (menuSelection_ <= 3)
        return MenuAction::OpenLibrary;
    if (menuSelection_ == 4)
        return MenuAction::OpenWifi;
    if (menuSelection_ == 5)
        return MenuAction::OpenAudio;
    return MenuAction::ChangePin;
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
    KiddosAudio::SettingsStore store;
    if (store.load(audioSettings)) {
        audioMaximum_ = audioSettings.maximum;
        audioSettingsReady_ = true;
    } else {
        std::error_code audioError;
        if (!std::filesystem::exists("/storage/.config/kiddos/audio.conf",
                                     audioError) && !audioError) {
            audioSettings = KiddosAudio::Settings{};
            audioSettingsReady_ = store.ensure(audioSettings);
            audioMaximum_ = audioSettings.maximum;
        } else {
            audioSettingsReady_ = false;
        }
    }
    return ready_;
}

void ParentCenterController::openCategory(KiddosLibrary::Category category) {
    category_ = category;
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
    const int visibleRows = 4;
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
    if (playMode() == KiddosLibrary::PlayMode::Direct) {
        return KiddosLibrary::assign(slots_, category_, 0, reference) &&
               persistSlots();
    }

    auto& approved = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    const auto found = std::find(approved.begin(), approved.end(), reference);
    const auto previous = experience_;
    if (found == approved.end())
        approved.push_back(reference);
    else
        approved.erase(found);
    if (!persistExperience()) {
        experience_ = previous;
        return false;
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

    auto& approved = experience_.approvedItems[
        static_cast<std::size_t>(category_)];
    const auto previous = experience_;
    approved.clear();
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
    const bool enteringChoose =
        experience_.modes[index] == KiddosLibrary::PlayMode::Direct;
    experience_.modes[index] =
        enteringChoose
            ? KiddosLibrary::PlayMode::Choose
            : KiddosLibrary::PlayMode::Direct;
    if (enteringChoose && !slots_[index][0].empty()) {
        auto& approved = experience_.approvedItems[index];
        if (std::find(approved.begin(), approved.end(), slots_[index][0]) ==
            approved.end())
            approved.push_back(slots_[index][0]);
    }
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    rebuildItems();
    librarySelection_ = 0;
    libraryScroll_ = 0;
    return true;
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
    const int visibleRows = 4;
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

    KiddosAudio::SettingsStore store;
    KiddosAudio::Settings updated;
    if (!store.setMaximum(next, updated)) {
        audioSettingsReady_ = false;
        return false;
    }

    audioMaximum_ = updated.maximum;
    KiddosServices::HardwareServiceClient().reloadAudioSettings();
    return true;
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
        kCoreRoots, items_[index].platform);
    progressGameName_ = items_[index].title;
    progressMode_ = progressStore_.modeFor(progressGamePath_);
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
    progressSelection_ = std::clamp(progressSelection_ + delta, 0, 4);
}

bool ParentCenterController::applyGameProgressSelection() {
    if (progressGamePath_.empty()) return false;
    if (progressSelection_ == 3) return toggleEasyMode();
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
    return 2;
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
    const auto discovered =
        KiddosLibrary::discover(romRoot_, category_, kCoreRoots);
    items_.clear();
    if (playMode() == KiddosLibrary::PlayMode::Direct) {
        items_ = discovered;
    } else {
        const auto& approved = experience_.approvedItems[
            static_cast<std::size_t>(category_)];
        for (const auto& reference : approved) {
            const auto found = std::find_if(discovered.begin(), discovered.end(),
                [&](const KiddosLibrary::Item& item) {
                    return itemReference(item) == reference;
                });
            if (found != discovered.end()) items_.push_back(*found);
        }
        for (const auto& item : discovered) {
            const auto reference = itemReference(item);
            if (std::find(approved.begin(), approved.end(), reference) ==
                approved.end())
                items_.push_back(item);
        }
    }
    librarySelection_ = std::clamp(
        librarySelection_, 0,
        static_cast<int>(items_.size()) + libraryItemOffset() - 1);
    const int visibleRows = category_ == KiddosLibrary::Category::Music ? 3 : 4;
    libraryScroll_ = std::clamp(
        libraryScroll_, 0, std::max(0, static_cast<int>(items_.size()) - visibleRows));
}
