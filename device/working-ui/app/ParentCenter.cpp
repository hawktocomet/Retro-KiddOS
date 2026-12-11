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
      visualStyleStore_(configRoot_ / "game-visual-styles.conf"),
      gameDisplayProfileStore_(configRoot_ / "game-display-profiles.conf"),
      mediaDisplayProfileStore_(configRoot_ / "media-display-profiles.conf") {
    if (coreRoots_.empty())
        coreRoots_ = {"/storage/cores", "/usr/lib/libretro"};
}

int ParentCenterController::menuSelection() const { return menuSelection_; }

void ParentCenterController::setMenuSelection(int selection) {
    menuSelection_ = std::clamp(selection, 0, 8);
}

void ParentCenterController::moveMenuSelection(int delta) {
    menuSelection_ = (menuSelection_ + delta + 9) % 9;
}

ParentCenterController::MenuAction
ParentCenterController::selectedMenuAction() const {
    if (menuSelection_ <= 3) return MenuAction::OpenLibrary;
    if (menuSelection_ == 4) return MenuAction::OpenWifi;
    if (menuSelection_ == 5) return MenuAction::OpenAudio;
    if (menuSelection_ == 6) return MenuAction::OpenAppearance;
    if (menuSelection_ == 7) return MenuAction::ChangePin;
    return MenuAction::OpenDeviceInfo;
}

KiddosLibrary::Category ParentCenterController::selectedCategory() const {
    return static_cast<KiddosLibrary::Category>(menuSelection_);
}

bool ParentCenterController::initialize() {
    // Migrate legacy integer scaling values on a best-effort basis. A config
    // write failure must not prevent Home or Parent Mode from opening.
    (void)gameDisplayProfileStore_.migrateLegacyScalingPreferences();
    std::error_code error;
    bool slotsReady = false;
    if (std::filesystem::exists(slotsPath_, error)) {
        slotsReady = !error && KiddosLibrary::loadSlots(slotsPath_, slots_);
    } else if (!error) {
        slotsReady = KiddosLibrary::saveSlots(slotsPath_, slots_);
    }

    std::array<std::vector<KiddosLibrary::Item>, 4> catalogs;
    const std::array<KiddosLibrary::Category, 4> categories = {
        KiddosLibrary::Category::Games, KiddosLibrary::Category::Movies,
        KiddosLibrary::Category::Music, KiddosLibrary::Category::TVShows
    };
    for (std::size_t index = 0; index < categories.size(); ++index)
        catalogs[index] = KiddosLibrary::discover(
            romRoot_, categories[index], coreRoots_);

    const bool experienceReady = slotsReady &&
        KiddosLibrary::loadOrMigrateExperience(
            experiencePath_, slots_, experience_, nullptr, &catalogs,
            romRoot_);
    ready_ = slotsReady && experienceReady;
    if (ready_) rebuildItems();

    KiddosAudio::Settings audioSettings;
    KiddosAudio::SettingsStore audioStore((configRoot_ / "audio.conf").string());
    if (audioStore.load(audioSettings)) {
        audioMaximum_ = audioSettings.maximum;
        audioSettingsReady_ = true;
    } else {
        std::error_code audioError;
        if (!std::filesystem::exists(configRoot_ / "audio.conf",
                                     audioError) && !audioError) {
            audioSettings = KiddosAudio::Settings{};
            audioSettingsReady_ = audioStore.ensure(audioSettings);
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
    if (!themeStore.loadOrDefault(themeIndex_)) themeIndex_ = 0;
    return ready_;
}

void ParentCenterController::openCategory(KiddosLibrary::Category category) {
    category_ = category;
    librarySelection_ = 0;
    itemSelection_ = 0;
    itemScroll_ = 0;
    rebuildItems();
}

void ParentCenterController::openLibrary() { librarySelection_ = 0; }

void ParentCenterController::moveSlot(int rowDelta, int columnDelta) {
    int row = slotSelection_ / 2;
    int column = slotSelection_ % 2;
    row = std::clamp(row + rowDelta, 0, 1);
    column = std::clamp(column + columnDelta, 0, 1);
    slotSelection_ = row * 2 + column;
}

int ParentCenterController::slotSelection() const { return slotSelection_; }

int ParentCenterController::categoryMenuRowCount() const {
    if (category_ == KiddosLibrary::Category::Games) return 5;
    if (category_ == KiddosLibrary::Category::Movies ||
        category_ == KiddosLibrary::Category::TVShows)
        return 3;
    return 2;
}

void ParentCenterController::moveLibrary(int delta) {
    librarySelection_ = std::clamp(librarySelection_ + delta, 0,
                                   categoryMenuRowCount() - 1);
}

int ParentCenterController::librarySelection() const {
    return librarySelection_;
}

std::string ParentCenterController::directAssignmentName() const {
    const auto& reference = slots_[static_cast<std::size_t>(category_)][0];
    if (reference.empty()) return "No item selected";
    const auto found = std::find_if(discoveredItems_.begin(),
        discoveredItems_.end(), [&](const auto& item) {
            return itemReference(item) == reference;
        });
    return found == discoveredItems_.end() ? "Item unavailable"
                                            : found->title;
}

bool ParentCenterController::togglePlayMode() {
    if (!ready_) return false;
    const auto index = static_cast<std::size_t>(category_);
    const auto previous = experience_;
    experience_.modes[index] = experience_.modes[index] ==
        KiddosLibrary::PlayMode::Direct ? KiddosLibrary::PlayMode::Choose
                                        : KiddosLibrary::PlayMode::Direct;
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    librarySelection_ = 0;
    return true;
}

bool ParentCenterController::toggleEasyMode() {
    return assistanceStore_.toggleEasyMode();
}

bool ParentCenterController::easyMode() const {
    return assistanceStore_.easyMode();
}

std::vector<std::string> ParentCenterController::systemVisualStyleRows() const {
    std::vector<std::string> rows;
    for (const auto& platform : KiddosGames::platforms()) {
        const bool installed = std::any_of(discoveredItems_.begin(),
            discoveredItems_.end(), [&](const auto& item) {
                return item.platform == platform.platform;
            });
        if (!installed) continue;
        const std::string row = std::string(platform.title) + "  •  ORIGINAL";
        if (std::find(rows.begin(), rows.end(), row) == rows.end())
            rows.push_back(row);
    }
    if (rows.empty()) rows.emplace_back("No games currently installed");
    return rows;
}

bool ParentCenterController::openGameDisplaySettings() {
    if (KiddosGames::GameDisplayProfileStore::platforms().empty())
        return false;
    gameDisplayEditing_ = false;
    gameDisplayPlatformSelection_ = 0;
    gameDisplaySettingSelection_ = 0;
    return true;
}

void ParentCenterController::moveGameDisplayPlatform(int delta) {
    const int count = static_cast<int>(gameDisplayPlatformCount());
    if (count <= 0 || delta == 0) return;
    gameDisplayPlatformSelection_ = std::clamp(
        gameDisplayPlatformSelection_ + delta, 0, count - 1);
}

bool ParentCenterController::selectGameDisplayPlatform() {
    const auto* platform = selectedGameDisplayPlatform();
    if (!platform) return false;
    if (!gameDisplayProfileStore_.profileForPlatform(
            platform->id, gameDisplayProfile_))
        return false;
    gameDisplaySettingSelection_ = 0;
    gameDisplayEditing_ = true;
    return true;
}

void ParentCenterController::moveGameDisplaySelection(int delta) {
    const auto* platform = selectedGameDisplayPlatform();
    if (!gameDisplayEditing_ || !platform || delta == 0) return;
    const bool hasExtendedSetting =
        KiddosGames::GameDisplayProfileStore::supportsGameBoyPalette(
            platform->id) || platform->id == "arcade";
    const int last = hasExtendedSetting ? 3 : 2;
    int next = std::clamp(gameDisplaySettingSelection_ + delta, 0, last);
    if (gameDisplayProfile_.bezelEnabled && next == 2)
        next = delta > 0 && last >= 3 ? 3 : 1;
    gameDisplaySettingSelection_ = next;
}

bool ParentCenterController::adjustGameDisplaySetting(int direction) {
    const auto* platform = selectedGameDisplayPlatform();
    if (!gameDisplayEditing_ || !platform || direction == 0) return false;
    auto next = gameDisplayProfile_;
    const auto step = [direction](int value, int count) {
        return (value + direction + count) % count;
    };
    if (gameDisplaySettingSelection_ == 0) {
        next.bezelEnabled = !next.bezelEnabled;
    } else if (gameDisplaySettingSelection_ == 1) {
        next.effect = static_cast<KiddosGames::GameScreenEffect>(step(
            static_cast<int>(next.effect), 5));
    } else if (gameDisplaySettingSelection_ == 2) {
        if (next.bezelEnabled) return false;
        int value = static_cast<int>(next.screenScaling);
        const int candidate = step(value, 2);
        next.screenScaling = static_cast<KiddosDisplay::Scaling>(candidate);
    } else if (gameDisplaySettingSelection_ == 3 &&
               KiddosGames::GameDisplayProfileStore::
                   supportsGameBoyPalette(platform->id)) {
        next.gameBoyPalette = static_cast<KiddosGames::GameBoyPalette>(step(
            static_cast<int>(next.gameBoyPalette), 3));
    } else if (gameDisplaySettingSelection_ == 3 &&
               platform->id == "arcade") {
        next.arcadeOrientation =
            next.arcadeOrientation == KiddosGames::ArcadeOrientation::Horizontal
                ? KiddosGames::ArcadeOrientation::Vertical
                : KiddosGames::ArcadeOrientation::Horizontal;
    } else {
        return false;
    }
    if (!gameDisplayProfileStore_.setProfileForPlatform(platform->id, next))
        return false;
    gameDisplayProfile_ = next;
    return true;
}

bool ParentCenterController::gameDisplayEditing() const {
    return gameDisplayEditing_;
}

int ParentCenterController::gameDisplayPlatformSelection() const {
    return gameDisplayPlatformSelection_;
}

int ParentCenterController::gameDisplaySettingSelection() const {
    return gameDisplaySettingSelection_;
}

const KiddosGames::GameDisplayProfile&
ParentCenterController::gameDisplayProfile() const {
    return gameDisplayProfile_;
}

const KiddosGames::GameDisplayPlatform*
ParentCenterController::selectedGameDisplayPlatform() const {
    const auto& values = KiddosGames::GameDisplayProfileStore::platforms();
    if (gameDisplayPlatformSelection_ < 0 ||
        static_cast<std::size_t>(gameDisplayPlatformSelection_) >=
            values.size())
        return nullptr;
    return &values[static_cast<std::size_t>(gameDisplayPlatformSelection_)];
}

std::size_t ParentCenterController::gameDisplayPlatformCount() const {
    return KiddosGames::GameDisplayProfileStore::platforms().size();
}

bool ParentCenterController::backGameDisplayLevel() {
    if (gameDisplayEditing_) {
        gameDisplayEditing_ = false;
        return true;
    }
    return false;
}

bool ParentCenterController::openMediaDisplaySettings(
    KiddosLibrary::Category category) {
    const char* key = category == KiddosLibrary::Category::Movies
        ? "movies" : category == KiddosLibrary::Category::TVShows
            ? "tvshows" : nullptr;
    if (!key || !mediaDisplayProfileStore_.scalingForCategory(
                    key, mediaDisplayScaling_))
        return false;
    mediaDisplayCategory_ = category;
    return true;
}

KiddosLibrary::Category ParentCenterController::mediaDisplayCategory() const {
    return mediaDisplayCategory_;
}

KiddosDisplay::Scaling ParentCenterController::mediaDisplayScaling() const {
    return mediaDisplayScaling_;
}

bool ParentCenterController::adjustMediaDisplayScaling(int direction) {
    if (direction == 0) return false;
    const char* key = mediaDisplayCategory_ == KiddosLibrary::Category::Movies
        ? "movies" : mediaDisplayCategory_ == KiddosLibrary::Category::TVShows
            ? "tvshows" : nullptr;
    if (!key) return false;
    const auto next = mediaDisplayScaling_ == KiddosDisplay::Scaling::Fit
        ? KiddosDisplay::Scaling::Stretch : KiddosDisplay::Scaling::Fit;
    if (!mediaDisplayProfileStore_.setScalingForCategory(key, next))
        return false;
    mediaDisplayScaling_ = next;
    return true;
}

bool ParentCenterController::openDirectItemPicker() {
    if (!ready_ || playMode() != KiddosLibrary::PlayMode::Direct)
        return false;
    rebuildItems();
    itemListPurpose_ = ItemListPurpose::DirectAssignment;
    const auto& current = slots_[static_cast<std::size_t>(category_)][0];
    const auto selected = std::find_if(items_.begin(), items_.end(),
        [&](const auto& item) { return itemReference(item) == current; });
    itemSelection_ = selected == items_.end() ? 0
        : static_cast<int>(selected - items_.begin());
    itemScroll_ = std::max(0, itemSelection_ - 4);
    return true;
}

bool ParentCenterController::openGameList() {
    if (!ready_ || category_ != KiddosLibrary::Category::Games)
        return false;
    rebuildItems();
    itemListPurpose_ = ItemListPurpose::GameSettings;
    itemSelection_ = 0;
    itemScroll_ = 0;
    return true;
}

ParentCenterController::ItemListPurpose
ParentCenterController::itemListPurpose() const { return itemListPurpose_; }

void ParentCenterController::moveItemList(int delta) {
    if (items_.empty() || delta == 0) return;
    itemSelection_ = std::clamp(itemSelection_ + delta, 0,
                                static_cast<int>(items_.size()) - 1);
    if (itemSelection_ < itemScroll_) itemScroll_ = itemSelection_;
    if (itemSelection_ >= itemScroll_ + 5) itemScroll_ = itemSelection_ - 4;
}

int ParentCenterController::itemListSelection() const { return itemSelection_; }
int ParentCenterController::itemListScroll() const { return itemScroll_; }

bool ParentCenterController::assignSelectedItem() {
    if (!ready_ || itemListPurpose_ != ItemListPurpose::DirectAssignment ||
        playMode() != KiddosLibrary::PlayMode::Direct || itemSelection_ < 0 ||
        static_cast<std::size_t>(itemSelection_) >= items_.size())
        return false;
    const auto previous = slots_;
    const auto reference = itemReference(
        items_[static_cast<std::size_t>(itemSelection_)]);
    if (!KiddosLibrary::assign(slots_, category_, 0, reference) ||
        !persistSlots()) {
        slots_ = previous;
        return false;
    }
    return true;
}

bool ParentCenterController::openGameProgress() {
    if (!ready_ || itemListPurpose_ != ItemListPurpose::GameSettings ||
        category_ != KiddosLibrary::Category::Games || itemSelection_ < 0 ||
        static_cast<std::size_t>(itemSelection_) >= items_.size())
        return false;
    const auto& item = items_[static_cast<std::size_t>(itemSelection_)];
    if (item.platform.empty()) return false;
    progressGamePath_ = item.path;
    progressGameCore_ = KiddosGames::installedCore(coreRoots_, item.platform);
    progressGameName_ = item.title;
    progressMode_ = progressStore_.modeFor(progressGamePath_);
    if (!visualStyleStore_.overrideForGame(itemReference(item), visualStyle_))
        visualStyle_ = KiddosGames::VisualStyle::UseSystemDefault;
    progressSelection_ = progressMode_ == KiddosGames::ProgressMode::Resume
        ? 0 : 1;
    if (KiddosGames::ProgressTrace::enabled()) {
        const auto state = progressStore_.retroArchStatePathFor(
            progressGamePath_, progressGameCore_);
        std::fprintf(stderr,
            "KiddOS progress trace: Parent Center game name=\"%s\" "
            "rom=\"%s\" core=\"%s\" mode=%s state_base=\"%s\"\n",
            progressGameName_.c_str(), progressGamePath_.c_str(),
            progressGameCore_.c_str(),
            progressMode_ == KiddosGames::ProgressMode::FreshStart
                ? "fresh-start" : "resume", state.c_str());
    }
    return true;
}

const std::vector<KiddosLibrary::Item>& ParentCenterController::items() const {
    return items_;
}
KiddosLibrary::Category ParentCenterController::category() const {
    return category_;
}
KiddosLibrary::PlayMode ParentCenterController::playMode() const {
    return experience_.modes[static_cast<std::size_t>(category_)];
}
KiddosLibrary::PlayMode ParentCenterController::playModeFor(
    KiddosLibrary::Category category) const {
    return experience_.modes[static_cast<std::size_t>(category)];
}
const KiddosLibrary::Slots& ParentCenterController::slots() const { return slots_; }
std::string ParentCenterController::itemReference(
    const KiddosLibrary::Item& item) const {
    return std::filesystem::path(item.path)
        .lexically_relative(romRoot_).generic_string();
}
bool ParentCenterController::ready() const { return ready_; }

const char* ParentCenterController::categoryName() const {
    switch (category_) {
        case KiddosLibrary::Category::Games: return "GAMES";
        case KiddosLibrary::Category::Movies: return "MOVIES";
        case KiddosLibrary::Category::Music: return "MUSIC PLAYLISTS";
        case KiddosLibrary::Category::TVShows: return "TV SHOWS";
    }
    return "CONTENT";
}

bool ParentCenterController::openOrderEditor() {
    if (!ready_ || playMode() != KiddosLibrary::PlayMode::Choose)
        return false;
    rebuildItems();
    orderItems_ = items_;
    orderBaseline_.clear();
    for (const auto& item : orderItems_)
        orderBaseline_.push_back(itemReference(item));
    orderSelection_ = 0;
    orderScroll_ = 0;
    orderMovePending_ = false;
    orderPickedReference_.clear();
    return true;
}

void ParentCenterController::moveOrderSelection(int delta) {
    if (orderItems_.empty() || delta == 0) return;
    const int next = std::clamp(orderSelection_ + delta, 0,
                                static_cast<int>(orderItems_.size()) - 1);
    if (orderMovePending_ && next != orderSelection_)
        std::swap(orderItems_[static_cast<std::size_t>(orderSelection_)],
                  orderItems_[static_cast<std::size_t>(next)]);
    orderSelection_ = next;
    if (orderSelection_ < orderScroll_) orderScroll_ = orderSelection_;
    if (orderSelection_ >= orderScroll_ + 5) orderScroll_ = orderSelection_ - 4;
    if (orderScroll_ < 0) orderScroll_ = 0;
}

bool ParentCenterController::toggleOrderMove() {
    if (orderItems_.empty()) return false;
    if (!orderMovePending_) {
        orderPickedIndex_ = orderSelection_;
        orderPickedReference_ = itemReference(
            orderItems_[static_cast<std::size_t>(orderSelection_)]);
        orderMovePending_ = true;
        return true;
    }

    const auto previous = experience_;
    auto& order = experience_.collectionOrder[static_cast<std::size_t>(category_)];
    order.clear();
    for (const auto& item : orderItems_) order.push_back(itemReference(item));
    if (!persistExperience()) {
        experience_ = previous;
        return false;
    }
    orderBaseline_ = order;
    orderMovePending_ = false;
    orderPickedReference_.clear();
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
    const auto picked = std::find_if(orderItems_.begin(), orderItems_.end(),
        [&](const auto& item) {
            return itemReference(item) == orderPickedReference_;
        });
    orderSelection_ = picked == orderItems_.end() ?
        std::clamp(orderPickedIndex_, 0,
            std::max(0, static_cast<int>(orderItems_.size()) - 1)) :
        static_cast<int>(picked - orderItems_.begin());
    orderScroll_ = std::min(orderScroll_, orderSelection_);
    if (orderSelection_ >= orderScroll_ + 5)
        orderScroll_ = orderSelection_ - 4;
    orderPickedReference_.clear();
    orderMovePending_ = false;
    return true;
}

int ParentCenterController::orderSelection() const { return orderSelection_; }
int ParentCenterController::orderScroll() const { return orderScroll_; }
bool ParentCenterController::orderMovePending() const {
    return orderMovePending_;
}
const std::vector<KiddosLibrary::Item>&
ParentCenterController::orderItems() const { return orderItems_; }

bool ParentCenterController::toggleMusicShuffle() {
    if (!ready_ || category_ != KiddosLibrary::Category::Music) return false;
    const auto previous = experience_;
    experience_.musicShuffle = !experience_.musicShuffle;
    if (!persistExperience()) { experience_ = previous; return false; }
    return true;
}

bool ParentCenterController::musicShuffle() const {
    return experience_.musicShuffle;
}

int ParentCenterController::audioMaximum() const { return audioMaximum_; }

bool ParentCenterController::adjustAudioMaximum(int direction) {
    if (!audioSettingsReady_ || direction == 0) return false;
    const int next = std::clamp(audioMaximum_ +
        (direction > 0 ? KiddosAudio::kLogicalVolumeStep
                       : -KiddosAudio::kLogicalVolumeStep),
        0, KiddosAudio::kLogicalVolumeMax);
    if (next == audioMaximum_) return false;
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
int ParentCenterController::themeIndex() const { return themeIndex_; }
bool ParentCenterController::setThemeIndex(int themeIndex) {
    if (themeIndex < 0 || themeIndex > 7) return false;
    ThemeSettingsStore store(configRoot_ / "theme.conf");
    if (!store.save(themeIndex)) return false;
    themeIndex_ = themeIndex;
    return true;
}

void ParentCenterController::moveGameProgressSelection(int delta) {
    progressSelection_ = std::clamp(progressSelection_ + delta, 0, 4);
}

bool ParentCenterController::applyGameProgressSelection() {
    if (progressGamePath_.empty()) return false;
    if (progressSelection_ == 4) {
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

bool ParentCenterController::openGameAssistance() {
    if (progressGamePath_.empty()) return false;
    KiddosGames::AssistanceGame game;
    assistanceAvailable_ = assistanceStore_.gameForRom(progressGamePath_, game);
    assistanceGameEnabled_ = assistanceAvailable_ ? game.enabled : true;
    assistanceFilter_ = KiddosGames::AssistanceFilter::Recommended;
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    if (assistanceCheats_.empty() && assistanceAvailable_) {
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
    constexpr int count = 3;
    int filter = static_cast<int>(assistanceFilter_);
    filter = (filter + (direction > 0 ? 1 : count - 1)) % count;
    assistanceFilter_ = static_cast<KiddosGames::AssistanceFilter>(filter);
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    assistanceSelection_ = std::clamp(assistanceSelection_, 0,
        static_cast<int>(assistanceCheats_.size()));
    assistanceScroll_ = std::min(assistanceScroll_,
        std::max(0, static_cast<int>(assistanceCheats_.size()) - 6));
}

void ParentCenterController::moveAssistanceSelection(int delta) {
    assistanceSelection_ = std::clamp(
        assistanceSelection_ + delta, 0,
        static_cast<int>(assistanceCheats_.size()));
    if (assistanceSelection_ == 0) {
        assistanceScroll_ = 0;
        return;
    }
    const int cheatSelection = assistanceSelection_ - 1;
    if (cheatSelection < assistanceScroll_)
        assistanceScroll_ = cheatSelection;
    if (cheatSelection >= assistanceScroll_ + 6)
        assistanceScroll_ = cheatSelection - 5;
}

bool ParentCenterController::toggleSelectedAssistance() {
    if (progressGamePath_.empty() || !assistanceAvailable_) return false;
    if (assistanceSelection_ == 0) {
        if (!assistanceStore_.toggleGameEnabled(progressGamePath_)) return false;
        assistanceGameEnabled_ = !assistanceGameEnabled_;
        return true;
    }
    const int cheatSelection = assistanceSelection_ - 1;
    if (cheatSelection < 0 ||
        static_cast<std::size_t>(cheatSelection) >= assistanceCheats_.size())
        return false;
    const std::string id = assistanceCheats_[
        static_cast<std::size_t>(cheatSelection)].id;
    if (!assistanceStore_.toggleCheat(progressGamePath_, id)) return false;
    assistanceCheats_ = assistanceStore_.cheatsForRom(
        progressGamePath_, assistanceFilter_);
    assistanceSelection_ = std::clamp(assistanceSelection_, 0,
        static_cast<int>(assistanceCheats_.size()));
    assistanceScroll_ = std::min(assistanceScroll_,
        std::max(0, static_cast<int>(assistanceCheats_.size()) - 6));
    return true;
}

bool ParentCenterController::assistanceAvailable() const {
    return assistanceAvailable_;
}
bool ParentCenterController::assistanceGameEnabled() const {
    return assistanceGameEnabled_;
}
KiddosGames::AssistanceFilter
ParentCenterController::assistanceFilter() const { return assistanceFilter_; }
const std::vector<KiddosGames::CheatOption>&
ParentCenterController::assistanceCheats() const { return assistanceCheats_; }
int ParentCenterController::assistanceSelection() const {
    return assistanceSelection_;
}
int ParentCenterController::assistanceScroll() const { return assistanceScroll_; }

bool ParentCenterController::persistSlots() {
    return ready_ && KiddosLibrary::saveSlots(slotsPath_, slots_);
}
bool ParentCenterController::persistExperience() {
    return ready_ && KiddosLibrary::saveExperience(experiencePath_, experience_);
}

void ParentCenterController::rebuildItems() {
    discoveredItems_ = KiddosLibrary::discover(romRoot_, category_, coreRoots_);
    std::vector<KiddosLibrary::Item> ordered;
    ordered.reserve(discoveredItems_.size());
    const auto& references = experience_.collectionOrder[
        static_cast<std::size_t>(category_)];
    for (const auto& reference : references) {
        const auto found = std::find_if(discoveredItems_.begin(),
            discoveredItems_.end(), [&](const auto& item) {
                return itemReference(item) == reference;
            });
        if (found != discoveredItems_.end()) ordered.push_back(*found);
    }
    for (const auto& item : discoveredItems_)
        if (std::none_of(ordered.begin(), ordered.end(), [&](const auto& value) {
                return itemReference(value) == itemReference(item);
            }))
            ordered.push_back(item);
    items_ = std::move(ordered);
}
