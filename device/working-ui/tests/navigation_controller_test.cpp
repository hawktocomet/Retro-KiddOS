// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/NavigationController.hpp"
#include "../app/MusicBackPolicy.hpp"
#include "../app/MusicSeekPolicy.hpp"
#include "../app/ShutdownSignal.hpp"

#include <cstdlib>
#include <iostream>

namespace {
int failures = 0;

void check(bool condition, const char* description) {
    if (condition) {
        std::cout << "PASS: " << description << '\n';
    } else {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}
}

int main() {
    using KiddosNavigation::Screen;
    using KiddosApp::NavigationCommand;
    using KiddosApp::NavigationController;
    using KiddosApp::MusicBackDestination;

    check(KiddosApp::musicBackDestination(Screen::NowPlaying, false) ==
              MusicBackDestination::StayOnNowPlaying,
          "B does not exit active Now Playing playback");
    check(KiddosApp::musicBackDestination(Screen::MusicPlaylist, true) ==
              MusicBackDestination::NowPlaying,
          "B in Track Selection returns to Now Playing");
    check(KiddosApp::musicBackDestination(Screen::MusicPlaylist, false) ==
              MusicBackDestination::MusicCollection,
          "B in ordinary track browsing returns to playlists");

    check(KiddosInput::fromJoystickButton(13) ==
              KiddosInput::Action::Start,
          "controller START button maps to the music track selector action");
    check(KiddosInput::fromJoystickButton(8) == KiddosInput::Action::Up,
          "controller D-pad remains a distinct direction action");
    check(KiddosApp::storySeekSeconds(
              Screen::NowPlaying, KiddosInput::Action::Left, true) == -15.0,
          "Story D-pad left seeks backward by 15 seconds in Now Playing");
    check(KiddosApp::storySeekSeconds(
              Screen::NowPlaying, KiddosInput::Action::Right, true) == 15.0,
          "Story D-pad right seeks forward by 15 seconds in Now Playing");
    check(KiddosApp::storySeekSeconds(
              Screen::MusicPlaylist, KiddosInput::Action::Left, true) == 0.0 &&
          KiddosApp::storySeekSeconds(
              Screen::NowPlaying, KiddosInput::Action::Left, false) == 0.0,
          "story seek mapping does not conflict with browsing or Music controls");
    KiddosApp::terminationRequested = 0;
    KiddosApp::recordTerminationSignal(SIGTERM);
    check(KiddosApp::terminationRequested != 0,
          "termination signals request the graceful application cleanup path");
    KiddosApp::terminationRequested = 0;

    const Screen eligible[] = {
        Screen::Home, Screen::Games, Screen::Movies, Screen::TVShows,
        Screen::Music,
        Screen::SelectedGame, Screen::GameInfo
    };

    for (Screen screen : eligible)
        check(NavigationController::startMenuEligible(screen),
              "Start menu is eligible from a normal player screen");

    const Screen ineligible[] = {
        Screen::SystemMenu, Screen::PinEntry, Screen::ParentCenter,
        Screen::ParentSlots, Screen::ParentLibrary, Screen::NowPlaying,
        Screen::MusicPlaylist,
        Screen::ParentGameProgress, Screen::ConfirmGameProgressReset,
        Screen::WifiSettings,
        Screen::WifiPassword, Screen::ConfirmShutdown
    };

    for (Screen screen : ineligible)
        check(!NavigationController::startMenuEligible(screen),
              "Start menu is blocked from a modal/parent screen");

    check(NavigationController::confirmationCommand(
              Screen::Movies, true) == NavigationCommand::LaunchMovie,
          "valid movie selection requests movie launch");
    check(NavigationController::confirmationCommand(
              Screen::Movies, false) == NavigationCommand::None,
          "invalid movie selection requests no action");
    check(NavigationController::confirmationCommand(
              Screen::TVShows, true) == NavigationCommand::LaunchTVShow,
          "valid TV selection requests show launch");
    check(NavigationController::confirmationCommand(
              Screen::TVShows, false) == NavigationCommand::None,
          "invalid TV selection requests no action");
    check(NavigationController::confirmationCommand(
              Screen::SelectedGame, true, 0) == NavigationCommand::LaunchGame,
          "Play action requests game launch");
    check(NavigationController::confirmationCommand(
              Screen::SelectedGame, true, 1) == NavigationCommand::None,
          "Game Info action does not request game launch");
    check(NavigationController::confirmationCommand(
              Screen::SelectedGame, false, 0) == NavigationCommand::None,
          "unavailable game does not request launch");
    check(NavigationController::confirmationCommand(
              Screen::ConfirmShutdown, true, 0, true) ==
              NavigationCommand::Shutdown,
          "accepted shutdown requests application shutdown");
    check(NavigationController::confirmationCommand(
              Screen::ConfirmShutdown, true, 0, false) ==
              NavigationCommand::None,
          "rejected shutdown leaves application running");
    check(NavigationController::confirmationCommand(
              Screen::Home, true) == NavigationCommand::None,
          "ordinary screen confirmation produces no app command");

    KiddosNavigation::Navigation navigation;
    check(navigation.current() == Screen::Home,
          "navigation starts at Home");
    navigation.show(Screen::MusicPlaylist);
    navigation.openSystemMenu();
    check(navigation.current() == Screen::SystemMenu &&
          navigation.returnScreen() == Screen::MusicPlaylist,
          "System Menu preserves its return destination");
    navigation.closeSystemMenu();
    check(navigation.current() == Screen::MusicPlaylist,
          "System Menu restores its return destination");

    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return EXIT_FAILURE;
    }

    std::cout << "PASS: NavigationController command policy tests\n";
    return EXIT_SUCCESS;
}
