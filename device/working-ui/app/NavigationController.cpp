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
#include "../services/GameCatalog.hpp"
#include "../services/MediaPlaybackWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/PowerService.hpp"
#include "../ui/UI.hpp"

namespace KiddosApp {

using KiddosNavigation::Screen;

NavigationController::NavigationController(NavigationContext context)
    : context_(context) {}

NavigationCommand NavigationController::handleAction(KiddosInput::Action action) {
    switch (action) {
        case KiddosInput::Action::PreviousSection:
            if (context_.navigation.current() == Screen::NowPlaying) {
                const bool changed =
                    context_.musicPlayback.previousTrack(context_.ui);
                if (!changed && context_.musicPlayback.currentTrackIndex() >= 0)
                    SDL_Delay(1200);
            }
            break;
        case KiddosInput::Action::NextSection:
            if (context_.navigation.current() == Screen::NowPlaying) {
                const bool changed =
                    context_.musicPlayback.nextTrack(context_.ui);
                if (!changed && context_.musicPlayback.currentTrackIndex() >= 0)
                    SDL_Delay(1200);
            }
            break;
        case KiddosInput::Action::Back: handleBack(); break;
        case KiddosInput::Action::Confirm: return handleConfirm();
        case KiddosInput::Action::Up: handleUp(); break;
        case KiddosInput::Action::Down: handleDown(); break;
        case KiddosInput::Action::Left: handleLeft(); break;
        case KiddosInput::Action::Right: handleRight(); break;
        case KiddosInput::Action::Start: handleStart(); break;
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
    } else if (screen == Screen::PinEntry &&
               context_.pin.isChanging()) {
        cancelPinChange();
    } else if (screen == Screen::ParentLibrary) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ParentSlots) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ParentAudio) {
        screen = Screen::ParentCenter;
    } else if (screen == Screen::ConfirmShutdown ||
               screen == Screen::PinEntry ||
               screen == Screen::ParentCenter) {
        screen = Screen::SystemMenu;
    } else if (screen == Screen::SystemMenu) {
        context_.navigation.closeSystemMenu();
    } else if (screen == Screen::GameInfo) {
        screen = Screen::SelectedGame;
    } else if (screen == Screen::SelectedGame) {
        screen = Screen::Games;
    } else if (screen == Screen::MusicPlaylist) {
        screen = Screen::Music;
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
        context_.musicPlayback.togglePause();
    } else if (screen == Screen::WifiPassword) {
        if (activateWifiKeyboardKey(ui)) {
            screen = Screen::WifiSettings;
            refreshWifiSettings(ui);
        }
    } else if (screen == Screen::Home) {
        if (context_.homeSelected == 0) {
            context_.selectedGame = 0;
            context_.selectedGameAction = 0;
            if (KiddosServices::games()[0].available)
                return NavigationCommand::LaunchGame;
        } else if (context_.homeSelected == 1) {
            ui.mediaBrowser->movies.selectedRow = 0;
            ui.mediaBrowser->movies.scrollOffset = 0;
            return confirmationCommand(
                Screen::Movies, context_.mediaPlayback.hasMovie(0));
        } else if (context_.homeSelected == 2) {
            if (context_.musicPlayback.playSelectedTrack(ui, 0, 0))
                screen = Screen::NowPlaying;
        } else if (context_.homeSelected == 3) {
            ui.mediaBrowser->tvShows.selectedRow = 0;
            ui.mediaBrowser->tvShows.scrollOffset = 0;
            return confirmationCommand(
                Screen::TVShows, context_.mediaPlayback.hasTVShow(0));
        }
    } else if (screen == Screen::Music) {
        if (context_.musicBrowser.openSelectedPlaylist(
                *ui.mediaBrowser, KiddosServices::musicPlaylists()))
            screen = Screen::MusicPlaylist;
    } else if (screen == Screen::MusicPlaylist) {
        if (context_.musicPlayback.playSelectedTrack(
                ui, ui.mediaBrowser->musicPlaylistIndex,
                ui.mediaBrowser->musicTracks.selectedRow)) {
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
        if (KiddosServices::games()[context_.selectedGame].available) {
            screen = Screen::SelectedGame;
            context_.selectedGameAction = 0;
        }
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
            if (context_.parentCenter.clearSelectedSlot())
                screen = Screen::ParentCenter;
        } else if (context_.parentCenter.assignSelected()) {
            screen = Screen::ParentCenter;
        }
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
        context_.musicBrowser.moveTrackSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), -1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveUp();
    } else if (screen == Screen::Music) {
        context_.musicBrowser.movePlaylistSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), -2);
    } else if (screen == Screen::Movies) {
        ui.mediaBrowser->movies.selectedRow =
            context_.mediaPlayback.moveMovieSelection(
                ui.mediaBrowser->movies.selectedRow, -2);
        ui.mediaBrowser->movies.scrollOffset = 0;
    } else if (screen == Screen::TVShows) {
        ui.mediaBrowser->tvShows.selectedRow =
            context_.mediaPlayback.moveTVSelection(
                ui.mediaBrowser->tvShows.selectedRow, -2);
        ui.mediaBrowser->tvShows.scrollOffset = 0;
    } else if (screen == Screen::Games) {
        context_.gameGrid.moveUp();
        updateSelectedGameText(ui, context_.selectedGame);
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
    } else if (screen == Screen::ParentAudio) {
        context_.parentCenter.adjustAudioMaximum(1);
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
        context_.musicBrowser.moveTrackSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), 1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveDown();
    } else if (screen == Screen::Music) {
        context_.musicBrowser.movePlaylistSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), 2);
    } else if (screen == Screen::Movies) {
        ui.mediaBrowser->movies.selectedRow =
            context_.mediaPlayback.moveMovieSelection(
                ui.mediaBrowser->movies.selectedRow, 2);
        ui.mediaBrowser->movies.scrollOffset = 0;
    } else if (screen == Screen::TVShows) {
        ui.mediaBrowser->tvShows.selectedRow =
            context_.mediaPlayback.moveTVSelection(
                ui.mediaBrowser->tvShows.selectedRow, 2);
        ui.mediaBrowser->tvShows.scrollOffset = 0;
    } else if (screen == Screen::Games) {
        context_.gameGrid.moveDown();
        updateSelectedGameText(ui, context_.selectedGame);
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
    } else if (screen == Screen::ParentAudio) {
        context_.parentCenter.adjustAudioMaximum(-1);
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
        context_.musicBrowser.moveTrackSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), -1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveLeft();
    } else if (screen == Screen::Music) {
        context_.musicBrowser.movePlaylistSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), -1);
    } else if (screen == Screen::Movies) {
        ui.mediaBrowser->movies.selectedRow =
            context_.mediaPlayback.moveMovieSelection(
                ui.mediaBrowser->movies.selectedRow, -1);
        ui.mediaBrowser->movies.scrollOffset = 0;
    } else if (screen == Screen::TVShows) {
        ui.mediaBrowser->tvShows.selectedRow =
            context_.mediaPlayback.moveTVSelection(
                ui.mediaBrowser->tvShows.selectedRow, -1);
        ui.mediaBrowser->tvShows.scrollOffset = 0;
    } else if (screen == Screen::Games) {
        context_.gameGrid.moveLeft();
        updateSelectedGameText(ui, context_.selectedGame);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(0, -1);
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
        context_.musicBrowser.moveTrackSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), 1);
    } else if (screen == Screen::Home) {
        context_.homeGrid.moveRight();
    } else if (screen == Screen::Music) {
        context_.musicBrowser.movePlaylistSelection(
            *ui.mediaBrowser, KiddosServices::musicPlaylists(), 1);
    } else if (screen == Screen::Movies) {
        ui.mediaBrowser->movies.selectedRow =
            context_.mediaPlayback.moveMovieSelection(
                ui.mediaBrowser->movies.selectedRow, 1);
        ui.mediaBrowser->movies.scrollOffset = 0;
    } else if (screen == Screen::TVShows) {
        ui.mediaBrowser->tvShows.selectedRow =
            context_.mediaPlayback.moveTVSelection(
                ui.mediaBrowser->tvShows.selectedRow, 1);
        ui.mediaBrowser->tvShows.scrollOffset = 0;
    } else if (screen == Screen::Games) {
        context_.gameGrid.moveRight();
        updateSelectedGameText(ui, context_.selectedGame);
    } else if (screen == Screen::ParentSlots) {
        context_.parentCenter.moveSlot(0, 1);
    } else if (screen == Screen::WifiPassword) {
        moveWifiKeyboard(ui, 1, 0);
    } else if (screen == Screen::PinEntry) {
        context_.pin.moveCursor(1);
    }
}

void NavigationController::handleStart() {
    Screen& screen = context_.navigation.currentRef();
    UI& ui = context_.ui;

    if (screen == Screen::WifiPassword) {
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
