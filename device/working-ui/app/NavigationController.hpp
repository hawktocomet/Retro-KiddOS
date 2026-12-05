// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../input/Input.hpp"
#include "../navigation/Navigation.hpp"

#include <cstdint>

class UI;
namespace KiddosUI { class LibraryGrid; }
class ParentCenterController;

namespace KiddosApp {
class MusicBrowserController;
class MusicPlaybackController;
class PinScreenController;
}

namespace KiddosServices {
class MediaPlaybackWorkflow;
}

namespace KiddosApp {

struct NavigationContext {
    KiddosNavigation::Navigation& navigation;
    UI& ui;
    KiddosUI::LibraryGrid& homeGrid;
    KiddosUI::LibraryGrid& gameGrid;
    int& homeSelected;
    int& selectedGame;
    int& selectedGameAction;
    int& systemMenuSelection;
    ParentCenterController& parentCenter;
    PinScreenController& pin;
    MusicBrowserController& musicBrowser;
    MusicPlaybackController& musicPlayback;
    KiddosServices::MediaPlaybackWorkflow& mediaPlayback;
};

enum class NavigationCommand {
    None,
    LaunchGame,
    LaunchMovie,
    LaunchTVShow,
    Shutdown
};

class NavigationController {
public:
    explicit NavigationController(NavigationContext context);

    NavigationCommand handleAction(KiddosInput::Action action);
    void handleHat(std::uint8_t value);

    static constexpr NavigationCommand confirmationCommand(
        KiddosNavigation::Screen screen,
        bool itemAvailable,
        int selectedGameAction = 0,
        bool shutdownAccepted = false) {
        using KiddosNavigation::Screen;
        if (screen == Screen::Movies && itemAvailable)
            return NavigationCommand::LaunchMovie;
        if (screen == Screen::TVShows && itemAvailable)
            return NavigationCommand::LaunchTVShow;
        if (screen == Screen::SelectedGame &&
            itemAvailable && selectedGameAction == 0)
            return NavigationCommand::LaunchGame;
        if (screen == Screen::ConfirmShutdown && shutdownAccepted)
            return NavigationCommand::Shutdown;
        return NavigationCommand::None;
    }

    static constexpr bool startMenuEligible(KiddosNavigation::Screen screen) {
        using KiddosNavigation::Screen;
        return screen == Screen::Home ||
               screen == Screen::Games ||
               screen == Screen::Movies ||
               screen == Screen::TVShows ||
               screen == Screen::Music ||
               screen == Screen::MusicPlaylist ||
               screen == Screen::SelectedGame ||
               screen == Screen::GameInfo;
    }

private:
    void handleBack();
    NavigationCommand handleConfirm();
    void handleUp();
    void handleDown();
    void handleLeft();
    void handleRight();
    void handleStart();
    void moveCollection(int direction);
    void moveMusicTrackGrid(int direction);
    void pageCollection(int direction);
    void beginPinChange();
    void cancelPinChange();
    void submitPin();
    void handleParentSettings();

    NavigationContext context_;
};

} // namespace KiddosApp
