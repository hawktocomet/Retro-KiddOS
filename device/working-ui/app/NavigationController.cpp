// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "NavigationController.hpp"

#include "MusicBrowserController.hpp"
#include "MusicPlaybackController.hpp"
#include "ParentCenter.hpp"
#include "PinScreenController.hpp"

#include <SDL.h>
#include <algorithm>

#include "../navigation/LibraryGrid.hpp"
#include "../navigation/CollectionGrid.hpp"
#include "../services/GameCatalog.hpp"
#include "../services/MediaPlaybackWorkflow.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/PowerService.hpp"
#include "../services/TVShowCatalog.hpp"
#include "../ui/UI.hpp"

namespace KiddosApp {

using KiddosNavigation::Screen;

NavigationController::NavigationController(NavigationContext context)
    : context_(context) {}

NavigationCommand NavigationController::handleAction(KiddosInput::Action action) {
    switch (action) {
        case KiddosInput::Action::PreviousSection:
            if (context_.navigation.current() == Screen::NowPlaying ||
                context_.navigation.current() == Screen::MusicPlaylist) {
                const bool changed =
                    context_.musicPlayback.previousTrack(context_.ui);
                if (changed && context_.navigation.current() == Screen::MusicPlaylist) {
                    auto& selection = context_.ui.mediaBrowser->musicTracks;
                    selection.selectedRow = context_.musicPlayback.currentTrackIndex();
                    selection.scrollOffset =
                        KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
                    refreshMusicTrackArtwork(context_.ui,
                        context_.ui.mediaBrowser->musicPlaylistIndex,
                        selection.scrollOffset, selection.selectedRow);
                }
                if (!changed && context_.musicPlayback.currentTrackIndex() >= 0)
                    SDL_Delay(1200);
            } else if (context_.navigation.current() ==
                       Screen::ParentGameAssistance) {
                context_.parentCenter.cycleAssistanceFilter(-1);
            } else if (context_.navigation.current() == Screen::ParentLibrary) {
                if (context_.parentCenter.librarySelection() == 2)
                    context_.parentCenter.cycleApprovalFilter(-1);
                else if (context_.parentCenter.librarySelection() >=
                         context_.parentCenter.libraryItemOffset())
                    context_.parentCenter.moveLibrary(-3);
            } else pageCollection(-1);
            break;
        case KiddosInput::Action::NextSection:
            if (context_.navigation.current() == Screen::NowPlaying ||
                context_.navigation.current() == Screen::MusicPlaylist) {
                const bool changed =
                    context_.musicPlayback.nextTrack(context_.ui);
                if (changed && context_.navigation.current() == Screen::MusicPlaylist) {
                    auto& selection = context_.ui.mediaBrowser->musicTracks;
                    selection.selectedRow = context_.musicPlayback.currentTrackIndex();
                    selection.scrollOffset =
                        KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
                    refreshMusicTrackArtwork(context_.ui,
                        context_.ui.mediaBrowser->musicPlaylistIndex,
                        selection.scrollOffset, selection.selectedRow);
                }
                if (!changed && context_.musicPlayback.currentTrackIndex() >= 0)
                    SDL_Delay(1200);
            } else if (context_.navigation.current() ==
                       Screen::ParentGameAssistance) {
                context_.parentCenter.cycleAssistanceFilter(1);
            } else if (context_.navigation.current() == Screen::ParentLibrary) {
                if (context_.parentCenter.librarySelection() == 2)
                    context_.parentCenter.cycleApprovalFilter(1);
                else if (context_.parentCenter.librarySelection() >=
                         context_.parentCenter.libraryItemOffset())
                    context_.parentCenter.moveLibrary(3);
            } else pageCollection(1);
            break;
        case KiddosInput::Action::Back: handleBack(); break;
        case KiddosInput::Action::Confirm: return handleConfirm();
        case KiddosInput::Action::Up: handleUp(); break;
        case KiddosInput::Action::Down: handleDown(); break;
        case KiddosInput::Action::Left: handleLeft(); break;
        case KiddosInput::Action::Right: handleRight(); break;
        case KiddosInput::Action::Start: handleStart(); break;
        case KiddosInput::Action::ParentSettings: handleParentSettings(); break;
        case KiddosInput::Action::MusicRepeat:
            if (context_.navigation.current() == Screen::NowPlaying &&
                context_.musicPlayback.toggleRepeatPlaylist())
                context_.ui.musicRepeatEnabled =
                    context_.musicPlayback.repeatPlaylistEnabled();
            else if (context_.navigation.current() ==
                     Screen::ParentGameAssistance)
                context_.parentCenter.moveAssistanceSelection(6);
            break;
        case KiddosInput::Action::None: break;
    }
    return NavigationCommand::None;
}

void NavigationController::handleBack() {
    Screen& screen = context_.navigation.currentRef();
    UI& ui = context_.ui;

    if (screen == Screen::WifiPassword) {
        if (!ui.wifi.password.empty()) {
            ui.wifi.password.pop_back();
        } else {
            screen = Screen::WifiSettings;
            refreshWifiSettings(ui);
        }
        ui.wifi.passwordCursor = static_cast<int>(ui.wifi.password.size());
    } else if (screen == Screen::WifiSettings) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ConfirmForgetWifi) {
        screen = Screen::WifiSettings;
    } else if (screen == Screen::PinEntry &&
               context_.pin.isChanging()) {
        cancelPinChange();
    } else if (screen == Screen::ParentLibrary) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ParentContentOrder) {
        if (!context_.parentCenter.cancelOrderMove())
            screen = Screen::ParentLibrary;
    } else if (screen == Screen::ParentGameProgress) {
        screen = Screen::ParentLibrary;
    } else if (screen == Screen::ParentGameAssistance) {
        screen = Screen::ParentGameProgress;
    } else if (screen == Screen::ConfirmGameProgressReset) {
        screen = Screen::ParentGameProgress;
    } else if (screen == Screen::ParentSlots) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ParentAudio) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ParentAppearance ||
               screen == Screen::ParentDeviceInfo) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ConfirmShutdown ||
               screen == Screen::PinEntry ||
               screen == Screen::ParentCenter) {
        screen = Screen::SystemMenu;
    } else if (screen == Screen::SystemMenu) {
        context_.navigation.closeSystemMenu();
    } else if (screen == Screen::GameInfo) {
        screen = Screen::SelectedGame;
    } else if (screen == Screen::NowPlaying) {
        context_.musicPlayback.stopAndRemember(ui);
        screen = Screen::Home;
    } else if (screen == Screen::SelectedGame) {
        screen = Screen::Games;
    } else if (screen == Screen::MusicPlaylist) {
        if (ui.mediaBrowser->musicTrackListFromNowPlaying) {
            ui.mediaBrowser->musicTrackListFromNowPlaying = false;
            screen = Screen::NowPlaying;
        } else {
            screen = Screen::Music;
        }
    } else if (screen == Screen::TVShows ||
               screen == Screen::Movies ||
               screen == Screen::Music ||
               screen == Screen::Games) {
        screen = Screen::Home;
    }
}

NavigationCommand NavigationController::handleConfirm() {
    Screen& screen = context_.navigation.currentRef();
    UI& ui = context_.ui;

    if (screen == Screen::NowPlaying) {
        context_.musicPlayback.togglePause(ui);
    } else if (screen == Screen::WifiPassword) {
        if (activateWifiKeyboardKey(ui)) {
            screen = Screen::WifiSettings;
            refreshWifiSettings(ui);
        }
    } else if (screen == Screen::Home) {
        if (context_.homeSelected < 0 || context_.homeSelected > 3 ||
            !ui.homeAvailable[context_.homeSelected])
            return NavigationCommand::None;
        if (context_.homeSelected == 0) {
            if (context_.parentCenter.playModeFor(
                    KiddosLibrary::Category::Games) ==
                KiddosLibrary::PlayMode::Direct) {
                context_.selectedGame = 0;
                if (!KiddosServices::games().empty() &&
                    KiddosServices::games()[0].available)
                    return NavigationCommand::LaunchGame;
            } else {
                auto& selection = ui.mediaBrowser->games;
                KiddosUI::CollectionGrid::normalize(
                    selection.selectedRow,
                    static_cast<int>(KiddosServices::games().size()));
                selection.scrollOffset =
                    KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
                context_.selectedGame = selection.selectedRow;
                screen = Screen::Games;
                refreshGameArtwork(ui);
            }
        } else if (context_.homeSelected == 1) {
            if (context_.parentCenter.playModeFor(
                    KiddosLibrary::Category::Movies) ==
                KiddosLibrary::PlayMode::Direct) {
                ui.mediaBrowser->movies.selectedRow = 0;
                ui.mediaBrowser->movies.scrollOffset = 0;
                return confirmationCommand(
                    Screen::Movies, context_.mediaPlayback.hasMovie(0));
            }
            auto& selection = ui.mediaBrowser->movies;
            KiddosUI::CollectionGrid::normalize(
                selection.selectedRow,
                static_cast<int>(KiddosServices::movies().size()));
            selection.scrollOffset =
                KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
            screen = Screen::Movies;
            refreshMediaArtwork(ui);
        } else if (context_.homeSelected == 2) {
            if (context_.parentCenter.playModeFor(
                    KiddosLibrary::Category::Music) ==
                KiddosLibrary::PlayMode::Direct) {
                if (context_.musicPlayback.playPlaylist(
                        ui, 0, *ui.mediaBrowser))
                    screen = Screen::NowPlaying;
            } else {
                auto& selection = ui.mediaBrowser->music;
                KiddosUI::CollectionGrid::normalize(
                    selection.selectedRow,
                    static_cast<int>(KiddosServices::musicPlaylists().size()));
                selection.scrollOffset =
                    KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
                screen = Screen::Music;
                refreshMediaArtwork(ui);
            }
        } else if (context_.homeSelected == 3) {
            if (context_.parentCenter.playModeFor(
                    KiddosLibrary::Category::TVShows) ==
                KiddosLibrary::PlayMode::Direct) {
                ui.mediaBrowser->tvShows.selectedRow = 0;
                ui.mediaBrowser->tvShows.scrollOffset = 0;
                return confirmationCommand(
                    Screen::TVShows, context_.mediaPlayback.hasTVShow(0));
            }
            auto& selection = ui.mediaBrowser->tvShows;
            KiddosUI::CollectionGrid::normalize(
                selection.selectedRow,
                static_cast<int>(KiddosServices::tvShows().size()));
            selection.scrollOffset =
                KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
            screen = Screen::TVShows;
            refreshMediaArtwork(ui);
        }
    } else if (screen == Screen::Music) {
        if (context_.musicBrowser.openSelectedPlaylist(
                *ui.mediaBrowser, KiddosServices::musicPlaylists()) &&
            context_.musicPlayback.playPlaylist(
                ui, ui.mediaBrowser->musicPlaylistIndex, *ui.mediaBrowser))
            screen = Screen::NowPlaying;
    } else if (screen == Screen::MusicPlaylist) {
        if (context_.musicPlayback.playSelectedTrack(
                ui, ui.mediaBrowser->musicPlaylistIndex,
                ui.mediaBrowser->musicTracks.selectedRow)) {
            ui.mediaBrowser->musicTrackListFromNowPlaying = false;
            screen = Screen::NowPlaying;
        } else {
            SDL_Delay(1200);
        }
    } else if (screen == Screen::Movies) {
        return confirmationCommand(
            screen,
            context_.mediaPlayback.hasMovie(
                ui.mediaBrowser->movies.selectedRow));
    } else if (screen == Screen::TVShows) {
        return confirmationCommand(
            screen,
            context_.mediaPlayback.hasTVShow(
                ui.mediaBrowser->tvShows.selectedRow));
    } else if (screen == Screen::Games) {
        const auto& games = KiddosServices::games();
        if (context_.selectedGame >= 0 &&
            context_.selectedGame < static_cast<int>(games.size()) &&
            games[static_cast<std::size_t>(context_.selectedGame)].available)
            return NavigationCommand::LaunchGame;
    } else if (screen == Screen::SelectedGame) {
        if (!KiddosServices::games()[context_.selectedGame].available) {
            screen = Screen::Games;
        } else if (context_.selectedGameAction == 0) {
            return confirmationCommand(screen, true,
                                       context_.selectedGameAction);
        } else if (context_.selectedGameAction == 1) {
            screen = Screen::GameInfo;
        }
    } else if (screen == Screen::GameInfo) {
        screen = Screen::SelectedGame;
    } else if (screen == Screen::SystemMenu) {
        if (context_.systemMenuSelection == 1) {
            screen = Screen::ConfirmShutdown;
        } else {
            context_.pin.beginUnlock(ui);
            screen = Screen::PinEntry;
        }
    } else if (screen == Screen::PinEntry) {
        submitPin();
    } else if (screen == Screen::ParentCenter) {
        const auto menuAction = context_.parentCenter.selectedMenuAction();
        if (menuAction == ParentCenterController::MenuAction::OpenLibrary) {
            context_.parentCenter.openCategory(
                context_.parentCenter.selectedCategory());
            context_.parentCenter.openLibrary();
            screen = Screen::ParentLibrary;
        } else if (menuAction == ParentCenterController::MenuAction::OpenWifi) {
            updateWifiStatus(ui);
            ui.wifi.commandError = false;
            refreshWifiMenuText(ui);
            loadWifiNetworks(ui, true);
            screen = Screen::WifiSettings;
        } else if (menuAction == ParentCenterController::MenuAction::OpenAudio) {
            screen = Screen::ParentAudio;
        } else if (menuAction == ParentCenterController::MenuAction::OpenAppearance) {
            ui.themeSelection = context_.parentCenter.themeIndex();
            screen = Screen::ParentAppearance;
        } else if (menuAction == ParentCenterController::MenuAction::OpenDeviceInfo) {
            screen = Screen::ParentDeviceInfo;
        } else {
            beginPinChange();
        }
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.openLibrary();
        screen = Screen::ParentLibrary;
    } else if (screen == Screen::ParentLibrary) {
        if (!context_.parentCenter.ready()) {
            SDL_Delay(800);
        } else if (context_.parentCenter.librarySelection() == 0) {
            context_.parentCenter.togglePlayMode();
        } else if (context_.parentCenter.librarySelection() == 1) {
            if (context_.parentCenter.clearSelectedSlot() &&
                context_.parentCenter.playMode() ==
                    KiddosLibrary::PlayMode::Direct)
                screen = Screen::ParentCenter;
        } else if (context_.parentCenter.librarySelection() == 2) {
            context_.parentCenter.cycleApprovalFilter(1);
        } else if (context_.parentCenter.librarySelection() == 3) {
            context_.parentCenter.toggleItemOrder();
        } else if (context_.parentCenter.librarySelection() == 4) {
            const bool approve = context_.parentCenter.bulkActionApproves();
            if (!context_.parentCenter.bulkSetVisible(approve)) {
                bool containsDirectAssignment = false;
                if (!approve) {
                    const auto category = static_cast<std::size_t>(
                        context_.parentCenter.category());
                    for (const auto& item : context_.parentCenter.items()) {
                        const auto reference =
                            context_.parentCenter.itemReference(item);
                        if (!context_.parentCenter.itemApproved(item)) continue;
                        for (const auto& slot :
                             context_.parentCenter.slots()[category])
                            if (slot == reference)
                                containsDirectAssignment = true;
                    }
                }
                ui.hardwareNotice = containsDirectAssignment
                    ? "CANNOT HIDE ASSIGNED DIRECT PLAY CONTENT"
                    : "BULK CHANGE COULD NOT BE SAVED";
                ui.hardwareNoticeUntil = SDL_GetTicks() + 1900;
            } else {
                ui.hardwareNotice = approve
                    ? "SHOWN ITEMS APPROVED" : "SHOWN ITEMS HIDDEN";
                ui.hardwareNoticeUntil = SDL_GetTicks() + 1400;
            }
        } else if (context_.parentCenter.assignSelected()) {
            if (context_.parentCenter.playMode() ==
                KiddosLibrary::PlayMode::Direct)
                screen = Screen::ParentCenter;
            else {
                ui.hardwareNotice = "CONTENT APPROVAL UPDATED";
                ui.hardwareNoticeUntil = SDL_GetTicks() + 1300;
            }
        }
    } else if (screen == Screen::ParentContentOrder) {
        if (!context_.parentCenter.toggleOrderMove()) {
            ui.hardwareNotice = "ORDER SAVE FAILED";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 1800;
        }
    } else if (screen == Screen::ParentAppearance) {
        if (context_.parentCenter.setThemeIndex(ui.themeSelection)) {
            applyUITheme(ui, ui.themeSelection);
            ui.hardwareNotice = "THEME SAVED";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 1100;
        } else {
            ui.hardwareNotice = "THEME SAVE FAILED";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 1800;
        }
    } else if (screen == Screen::ParentGameProgress) {
        if (context_.parentCenter.gameProgressSelection() == 2) {
            screen = Screen::ConfirmGameProgressReset;
        } else if (context_.parentCenter.gameProgressSelection() == 4) {
            if (context_.parentCenter.openGameAssistance())
                screen = Screen::ParentGameAssistance;
        } else if (context_.parentCenter.applyGameProgressSelection()) {
            if (context_.parentCenter.gameProgressSelection() != 3 &&
                context_.parentCenter.gameProgressSelection() != 5)
                screen = Screen::ParentLibrary;
        }
    } else if (screen == Screen::ParentGameAssistance) {
        context_.parentCenter.toggleSelectedCheat();
    } else if (screen == Screen::ConfirmGameProgressReset) {
        const auto result = context_.parentCenter.resetSelectedResumePoint();
        if (result == KiddosGames::ResetResumePointResult::Removed) {
            screen = Screen::ParentLibrary;
            ui.hardwareNotice = "RESUME POINT RESET";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 1800;
        } else if (result == KiddosGames::ResetResumePointResult::AlreadyClear) {
            screen = Screen::ParentGameProgress;
            ui.hardwareNotice = "NO RESUME POINT FOUND";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 1800;
        } else {
            ui.hardwareNotice = "RESET FAILED - CHECK RESUME POINT";
            ui.hardwareNoticeUntil = SDL_GetTicks() + 2400;
        }
    } else if (screen == Screen::ConfirmForgetWifi) {
        const int index = ui.wifi.selectedRow - 2;
        if (index >= 0 && index < static_cast<int>(ui.wifi.networks.size())) {
            const auto& network = ui.wifi.networks[static_cast<size_t>(index)];
            const bool forgotten = KiddosServices::forgetWifiNetwork(
                "/storage/roms/.kiddos/wifi_helper.py", network.path);
            ui.wifi.listMessage = forgotten
                ? "SAVED NETWORK FORGOTTEN" : "COULD NOT FORGET NETWORK";
            updateWifiStatus(ui);
            (void)loadWifiNetworks(ui, false);
        } else {
            ui.wifi.listMessage = "NETWORK IS NO LONGER AVAILABLE";
        }
        screen = Screen::WifiSettings;
    } else if (screen == Screen::WifiSettings) {
        if (ui.wifi.selectedRow == 0) {
            toggleWifiPower(ui);
        } else if (ui.wifi.selectedRow == 1) {
            loadWifiNetworks(ui, true);
        } else if (ui.wifi.selectedRow - 2 <
                   static_cast<int>(ui.wifi.networks.size())) {
            const auto& network =
                ui.wifi.networks[static_cast<size_t>(ui.wifi.selectedRow - 2)];
            startWifiConnection(ui, network, "");
        }
    } else if (screen == Screen::ConfirmShutdown) {
        return confirmationCommand(
            screen, true, 0, KiddosServices::requestShutdown());
    }

    return NavigationCommand::None;
}

void NavigationController::handleUp() {
    Screen screen = context_.navigation.current();
    UI& ui = context_.ui;

    if (screen == Screen::MusicPlaylist) {
        moveMusicTrackGrid(-2);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveUp();
    } else if (screen == Screen::Music) {
        moveCollection(-2);
    } else if (screen == Screen::Movies) {
        moveCollection(-2);
    } else if (screen == Screen::TVShows) {
        moveCollection(-2);
    } else if (screen == Screen::Games) {
        moveCollection(-2);
    } else if (screen == Screen::SelectedGame) {
        context_.selectedGameAction = (context_.selectedGameAction + 1) % 2;
    } else if (screen == Screen::SystemMenu) {
        context_.systemMenuSelection = (context_.systemMenuSelection + 1) % 2;
    } else if (screen == Screen::ParentCenter) {
        context_.parentCenter.moveMenuSelection(-1);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(-1, 0);
    } else if (screen == Screen::ParentLibrary) {
        context_.parentCenter.moveLibrary(-1);
    } else if (screen == Screen::ParentGameProgress) {
        context_.parentCenter.moveGameProgressSelection(-1);
    } else if (screen == Screen::ParentGameAssistance) {
        context_.parentCenter.moveAssistanceSelection(-1);
    } else if (screen == Screen::ParentAudio) {
        if (context_.parentCenter.deviceSettingSelection() == 0)
            context_.parentCenter.adjustAudioMaximum(1);
        else
            context_.parentCenter.adjustBrightnessMaximum(1);
    } else if (screen == Screen::ParentContentOrder) {
        context_.parentCenter.moveOrderSelection(-1);
    } else if (screen == Screen::ParentAppearance) {
        context_.ui.themeSelection = (context_.ui.themeSelection + 7) % 8;
    } else if (screen == Screen::WifiSettings) {
        moveWifiSelection(ui, -1);
    } else if (screen == Screen::WifiPassword) {
        moveWifiKeyboard(ui, 0, -1);
    } else if (screen == Screen::PinEntry) {
        context_.pin.adjustDigit(1);
    }
}

void NavigationController::handleDown() {
    Screen screen = context_.navigation.current();
    UI& ui = context_.ui;

    if (screen == Screen::MusicPlaylist) {
        moveMusicTrackGrid(2);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveDown();
    } else if (screen == Screen::Music) {
        moveCollection(2);
    } else if (screen == Screen::Movies) {
        moveCollection(2);
    } else if (screen == Screen::TVShows) {
        moveCollection(2);
    } else if (screen == Screen::Games) {
        moveCollection(2);
    } else if (screen == Screen::SelectedGame) {
        context_.selectedGameAction = (context_.selectedGameAction + 1) % 2;
    } else if (screen == Screen::SystemMenu) {
        context_.systemMenuSelection = (context_.systemMenuSelection + 1) % 2;
    } else if (screen == Screen::ParentCenter) {
        context_.parentCenter.moveMenuSelection(1);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(1, 0);
    } else if (screen == Screen::ParentLibrary) {
        context_.parentCenter.moveLibrary(1);
    } else if (screen == Screen::ParentGameProgress) {
        context_.parentCenter.moveGameProgressSelection(1);
    } else if (screen == Screen::ParentGameAssistance) {
        context_.parentCenter.moveAssistanceSelection(1);
    } else if (screen == Screen::ParentAudio) {
        if (context_.parentCenter.deviceSettingSelection() == 0)
            context_.parentCenter.adjustAudioMaximum(-1);
        else
            context_.parentCenter.adjustBrightnessMaximum(-1);
    } else if (screen == Screen::ParentContentOrder) {
        context_.parentCenter.moveOrderSelection(1);
    } else if (screen == Screen::ParentAppearance) {
        context_.ui.themeSelection = (context_.ui.themeSelection + 1) % 8;
    } else if (screen == Screen::WifiSettings) {
        moveWifiSelection(ui, 1);
    } else if (screen == Screen::WifiPassword) {
        moveWifiKeyboard(ui, 0, 1);
    } else if (screen == Screen::PinEntry) {
        context_.pin.adjustDigit(-1);
    }
}

void NavigationController::handleLeft() {
    Screen screen = context_.navigation.current();
    UI& ui = context_.ui;

    if (screen == Screen::MusicPlaylist) {
        moveMusicTrackGrid(-1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveLeft();
    } else if (screen == Screen::Music) {
        moveCollection(-1);
    } else if (screen == Screen::Movies) {
        moveCollection(-1);
    } else if (screen == Screen::TVShows) {
        moveCollection(-1);
    } else if (screen == Screen::Games) {
        moveCollection(-1);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(0, -1);
    } else if (screen == Screen::ParentLibrary) {
        if (context_.parentCenter.librarySelection() == 2)
            context_.parentCenter.cyclePlatformFilter(-1);
        else if (context_.parentCenter.librarySelection() == 4)
            context_.parentCenter.cycleBulkAction();
    } else if (screen == Screen::ParentAudio) {
        context_.parentCenter.setDeviceSettingSelection(
            context_.parentCenter.deviceSettingSelection() - 1);
    } else if (screen == Screen::WifiPassword) {
        moveWifiKeyboard(ui, -1, 0);
    } else if (screen == Screen::PinEntry) {
        context_.pin.moveCursor(-1);
    }
}

void NavigationController::handleRight() {
    Screen screen = context_.navigation.current();
    UI& ui = context_.ui;

    if (screen == Screen::MusicPlaylist) {
        moveMusicTrackGrid(1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveRight();
    } else if (screen == Screen::Music) {
        moveCollection(1);
    } else if (screen == Screen::Movies) {
        moveCollection(1);
    } else if (screen == Screen::TVShows) {
        moveCollection(1);
    } else if (screen == Screen::Games) {
        moveCollection(1);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(0, 1);
    } else if (screen == Screen::ParentLibrary) {
        if (context_.parentCenter.librarySelection() == 2)
            context_.parentCenter.cyclePlatformFilter(1);
        else if (context_.parentCenter.librarySelection() == 4)
            context_.parentCenter.cycleBulkAction();
    } else if (screen == Screen::ParentAudio) {
        context_.parentCenter.setDeviceSettingSelection(
            context_.parentCenter.deviceSettingSelection() + 1);
    } else if (screen == Screen::WifiPassword) {
        moveWifiKeyboard(ui, 1, 0);
    } else if (screen == Screen::PinEntry) {
        context_.pin.moveCursor(1);
    }
}

void NavigationController::moveCollection(int direction) {
    const Screen screen = context_.navigation.current();
    UI& ui = context_.ui;
    bool changed = false;
    bool pageChanged = false;

    if (screen == Screen::Games) {
        auto& selection = ui.mediaBrowser->games;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::move(
            selection.selectedRow,
            static_cast<int>(KiddosServices::games().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        context_.selectedGame = selection.selectedRow;
        pageChanged = oldPage != selection.scrollOffset;
        if (pageChanged) refreshGameArtwork(ui);
    } else if (screen == Screen::Movies) {
        auto& selection = ui.mediaBrowser->movies;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::move(
            selection.selectedRow,
            static_cast<int>(KiddosServices::movies().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    } else if (screen == Screen::TVShows) {
        auto& selection = ui.mediaBrowser->tvShows;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::move(
            selection.selectedRow,
            static_cast<int>(KiddosServices::tvShows().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    } else if (screen == Screen::Music) {
        auto& selection = ui.mediaBrowser->music;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::move(
            selection.selectedRow,
            static_cast<int>(KiddosServices::musicPlaylists().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    }

    if (changed && pageChanged &&
        (screen == Screen::Movies || screen == Screen::TVShows ||
         screen == Screen::Music)) {
        refreshMediaArtwork(ui);
        beginArtworkPageTransition(ui, direction < 0 ? -1 : 1);
    } else if (changed && pageChanged && screen == Screen::Games) {
        beginArtworkPageTransition(ui, direction < 0 ? -1 : 1);
    }
}

void NavigationController::pageCollection(int direction) {
    const Screen screen = context_.navigation.current();
    UI& ui = context_.ui;
    bool changed = false;
    bool pageChanged = false;

    if (screen == Screen::Games) {
        auto& selection = ui.mediaBrowser->games;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::page(
            selection.selectedRow,
            static_cast<int>(KiddosServices::games().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        context_.selectedGame = selection.selectedRow;
        pageChanged = oldPage != selection.scrollOffset;
        if (pageChanged) refreshGameArtwork(ui);
    } else if (screen == Screen::Movies) {
        auto& selection = ui.mediaBrowser->movies;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::page(
            selection.selectedRow,
            static_cast<int>(KiddosServices::movies().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    } else if (screen == Screen::TVShows) {
        auto& selection = ui.mediaBrowser->tvShows;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::page(
            selection.selectedRow,
            static_cast<int>(KiddosServices::tvShows().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    } else if (screen == Screen::Music) {
        auto& selection = ui.mediaBrowser->music;
        const int oldPage = selection.scrollOffset;
        changed = KiddosUI::CollectionGrid::page(
            selection.selectedRow,
            static_cast<int>(KiddosServices::musicPlaylists().size()), direction);
        selection.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selection.selectedRow);
        pageChanged = oldPage != selection.scrollOffset;
    }

    if (changed && pageChanged &&
        (screen == Screen::Movies || screen == Screen::TVShows ||
         screen == Screen::Music)) {
        refreshMediaArtwork(ui);
        beginArtworkPageTransition(ui, direction);
    } else if (changed && pageChanged && screen == Screen::Games) {
        beginArtworkPageTransition(ui, direction);
    }
}

void NavigationController::handleStart() {
    Screen& screen = context_.navigation.currentRef();
    UI& ui = context_.ui;

    if (screen == Screen::NowPlaying) {
        const int playlist = context_.musicPlayback.currentPlaylistIndex();
        const int track = context_.musicPlayback.currentTrackIndex();
        if (playlist >= 0 && track >= 0) {
            ui.mediaBrowser->musicPlaylistIndex = playlist;
            ui.mediaBrowser->music.selectedRow = playlist;
            ui.mediaBrowser->musicTracks.selectedRow = track;
            ui.mediaBrowser->musicTracks.scrollOffset =
                KiddosUI::CollectionGrid::pageStart(track);
            ui.mediaBrowser->musicTrackListFromNowPlaying = true;
            refreshMusicTrackArtwork(ui, playlist,
                ui.mediaBrowser->musicTracks.scrollOffset, track);
            context_.navigation.show(Screen::MusicPlaylist);
        }
    } else if (screen == Screen::WifiPassword) {
        ui.wifi.keyboardRow = 3;
        ui.wifi.keyboardCol = 5;
        if (activateWifiKeyboardKey(ui)) {
            screen = Screen::WifiSettings;
            refreshWifiSettings(ui);
        }
    } else if (startMenuEligible(screen)) {
        context_.navigation.openSystemMenu();
    }
}

void NavigationController::handleParentSettings() {
    if (context_.navigation.current() == Screen::NowPlaying) {
        if (context_.musicPlayback.toggleShuffle())
            context_.ui.musicShuffleEnabled =
                context_.musicPlayback.shuffleEnabled();
        return;
    }
    if (context_.navigation.current() == Screen::WifiSettings) {
        const int index = context_.ui.wifi.selectedRow - 2;
        if (index >= 0 &&
            index < static_cast<int>(context_.ui.wifi.networks.size()) &&
            context_.ui.wifi.networks[static_cast<std::size_t>(index)].saved)
            context_.navigation.show(Screen::ConfirmForgetWifi);
        else {
            context_.ui.wifi.listMessage = "SELECT A SAVED NETWORK TO FORGET";
        }
        return;
    }
    if (context_.navigation.current() == Screen::ParentGameAssistance) {
        context_.parentCenter.moveAssistanceSelection(-6);
        return;
    }
    if (context_.navigation.current() != Screen::ParentLibrary)
        return;
    if (context_.parentCenter.librarySelection() == 3) {
        if (context_.parentCenter.openOrderEditor())
            context_.navigation.show(Screen::ParentContentOrder);
    } else if (context_.parentCenter.openGameProgress())
        context_.navigation.show(Screen::ParentGameProgress);
}

void NavigationController::moveMusicTrackGrid(int direction) {
    UI& ui = context_.ui;
    auto& selection = ui.mediaBrowser->musicTracks;
    const int oldPage = selection.scrollOffset;
    context_.musicBrowser.moveTrackSelection(
        *ui.mediaBrowser, KiddosServices::musicPlaylists(), direction);
    if (oldPage != selection.scrollOffset) {
        refreshMusicTrackArtwork(ui, ui.mediaBrowser->musicPlaylistIndex,
            selection.scrollOffset, context_.musicPlayback.currentTrackIndex());
        beginArtworkPageTransition(ui, direction < 0 ? -1 : 1);
    }
}

void NavigationController::handleHat(std::uint8_t value) {
    if (context_.navigation.current() != Screen::PinEntry)
        return;

    if (value & SDL_HAT_UP)
        context_.pin.adjustDigit(1);
    if (value & SDL_HAT_DOWN)
        context_.pin.adjustDigit(-1);
    if (value & SDL_HAT_LEFT)
        context_.pin.moveCursor(-1);
    if (value & SDL_HAT_RIGHT)
        context_.pin.moveCursor(1);
}

void NavigationController::beginPinChange() {
    context_.pin.beginChange(context_.ui);
    context_.navigation.show(Screen::PinEntry);
}

void NavigationController::cancelPinChange() {
    context_.pin.cancelChange();
    context_.navigation.show(Screen::ParentCenter);
}

void NavigationController::submitPin() {
    const KiddosPin::WorkflowResult result =
        context_.pin.submit(context_.ui);

    if (result == KiddosPin::WorkflowResult::Unlocked) {
        context_.navigation.show(Screen::ParentCenter);
        context_.parentCenter.setMenuSelection(0);
    } else if (result == KiddosPin::WorkflowResult::Changed) {
        context_.navigation.show(Screen::ParentCenter);
        context_.parentCenter.setMenuSelection(5);
    }
}

} // namespace KiddosApp
