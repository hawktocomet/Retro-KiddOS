// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "ParentCenter.hpp"

#include "../services/HardwareServiceClient.hpp"
#include "../../shared/AudioPolicy.hpp"
#include "../../shared/AudioSettingsStore.hpp"

#include <algorithm>
#include <system_error>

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
    if (std::filesystem::exists(slotsPath_, error)) {
        ready_ = !error && KiddosLibrary::loadSlots(slotsPath_, slots_);
    } else if (!error) {
        ready_ = KiddosLibrary::saveSlots(slotsPath_, slots_);
    } else {
        ready_ = false;
    }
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
    items_ = KiddosLibrary::discover(romRoot_, category_);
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
    const int total = static_cast<int>(items_.size()) + 1;
    librarySelection_ = std::clamp(librarySelection_ + delta, 0, total - 1);

    if (librarySelection_ == 0) {
        libraryScroll_ = 0;
        return;
    }

    const int selectedItem = librarySelection_ - 1;
    if (selectedItem < libraryScroll_)
        libraryScroll_ = selectedItem;
    if (selectedItem >= libraryScroll_ + 4)
        libraryScroll_ = selectedItem - 3;
}

bool ParentCenterController::assignSelected() {
    if (!ready_ || librarySelection_ <= 0)
        return false;

    const auto index = static_cast<std::size_t>(librarySelection_ - 1);
    if (index >= items_.size())
        return false;

    return KiddosLibrary::assign(
        slots_, category_, 0,
        itemReference(items_[index])) && persistSlots();
}

bool ParentCenterController::clearSelectedSlot() {
    if (!ready_)
        return false;

    return KiddosLibrary::clear(
        slots_, category_, 0) && persistSlots();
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

const KiddosLibrary::Slots& ParentCenterController::slots() const { return slots_; }
const std::vector<KiddosLibrary::Item>& ParentCenterController::items() const { return items_; }
KiddosLibrary::Category ParentCenterController::category() const { return category_; }
int ParentCenterController::slotSelection() const { return slotSelection_; }
int ParentCenterController::librarySelection() const { return librarySelection_; }
int ParentCenterController::libraryScroll() const { return libraryScroll_; }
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
