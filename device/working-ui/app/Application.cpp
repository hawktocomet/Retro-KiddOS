// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "Application.hpp"
#include "ParentCenter.hpp"
#include "MusicBrowserController.hpp"
#include "MusicPlaybackController.hpp"
#include "PinScreenController.hpp"
#include "NavigationController.hpp"
#include "CatalogRefreshController.hpp"

#include "../input/GamepadChordMonitor.hpp"
#include "../services/HardwareServiceClient.hpp"

#include <SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

#include "../ui/UI.hpp"
#include "../security/PinWorkflow.hpp"
#include "../security/pin_store.h"
#include "../services/GameCatalog.hpp"
#include "../services/GameLauncher.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/TVShowCatalog.hpp"
#include "../services/MediaPlaybackWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicWorkflow.hpp"
#include "../services/PowerService.hpp"
#include "../services/LibraryData.hpp"
#include "../services/MultiplayerSession.hpp"
#include "../services/MultiplayerLauncher.hpp"
#include <filesystem>
#include <vector>

Application::Application()
    : pinWorkflow_(std::make_unique<KiddosPin::PinWorkflow>(
          "/storage/.config/kiddos")),
      musicWorkflow_(std::make_unique<KiddosServices::MusicWorkflow>()),
      mediaPlaybackWorkflow_(std::make_unique<KiddosServices::MediaPlaybackWorkflow>()) {}

Application::~Application() = default;

int Application::run() {
    using namespace KiddosNavigation;

    KiddosUI::LibraryGrid& gameGrid = library_.grid();
    KiddosUI::LibraryGrid& homeGrid = homeGrid_;
    int& homeSelected = homeGrid.selectedRef();
    int& selected = gameGrid.selectedRef();
    int& action = action_;
    int& menuSelected = menuSelected_;
    Navigation& navigation = navigation_;
    Screen& screen = navigation.currentRef();

    const auto syncGameGrid = [&]() {
        std::array<bool, 4> occupied{};
        const auto& games = KiddosServices::games();

        for (int i = 0; i < 4 && i < static_cast<int>(games.size()); ++i)
            occupied[static_cast<std::size_t>(i)] = games[i].available;

        gameGrid.setOccupied(occupied);
    };
    KiddosApp::PinScreenController pinScreenController(*pinWorkflow_);
    KiddosServices::MusicWorkflow& musicWorkflow = *musicWorkflow_;
    KiddosApp::MusicPlaybackController musicPlaybackController(musicWorkflow);
    KiddosServices::MediaPlaybackWorkflow& mediaPlaybackWorkflow =
       *mediaPlaybackWorkflow_;
    ParentCenterController parentCenter;
    KiddosApp::MusicBrowserController musicBrowserController;
    bool& running = running_;

    KiddosInput::GamepadChordMonitor gamepadChordMonitor;
    KiddosServices::HardwareServiceClient hardwareService;
    KiddosMultiplayer::MultiplayerSession multiplayerSession;
    bool multiplayerActive = false;

    if (!parentCenter.initialize())
        std::fprintf(stderr, "KiddOS: native Parent Center slots unavailable or invalid.\n");

    if (!KiddosPin::initializePinStore("/storage/.config/kiddos")) {
        std::fprintf(stderr,
                     "KiddOS: PIN store initialization failed; refusing to start.\n");
        return 1;
    }

    while (running) {
        if (!KiddosServices::loadGameSlots()) {
            std::fprintf(stderr,
                         "KiddOS: game catalog load failed; refusing to open carousel.\n");
            return 1;
        }
        syncGameGrid();
        if (!KiddosServices::loadMusic()) {
            std::fprintf(stderr, "KiddOS: music catalog unavailable; continuing without music.\\n");
        }
        if (!KiddosServices::loadMovies()) {
            std::fprintf(stderr,
                         "KiddOS: movie catalog unavailable; continuing without movies.\n");
        }
        if (!KiddosServices::loadTVShows()) {
            std::fprintf(stderr,
                         "KiddOS: TV catalog unavailable; continuing without TV shows.\\n");
        }
        UI ui;
        if (!openUI(ui)) return 1;
        ui.mediaBrowser = &mediaBrowser_;
        updateSelectedGameText(ui, selected);

        // Restore Now Playing resources after UI recreation.
        musicPlaybackController.restoreUI(ui);

        // Parent Center atomically replaces the native slot configuration.
        constexpr const char* slotsPath =
            "/storage/.config/kiddos/slots.conf";
        KiddosApp::CatalogRefreshController catalogRefreshController(
            slotsPath, SDL_GetTicks());

        bool launchTVShow = false;
        bool launch = false;
        bool launchMovie = false;
        bool launchMultiplayer = false;
        std::optional<KiddosMultiplayer::GameDefinition> multiplayerGame;

        KiddosApp::NavigationController navigationController({
            navigation,
            ui,
            homeGrid,
            gameGrid,
            homeSelected,
            selected,
            action,
            menuSelected,
            parentCenter,
            pinScreenController,
            musicBrowserController,
            musicPlaybackController,
            mediaPlaybackWorkflow
        });

        bool hardwareMusicActive = false;
        auto lastMusicHeartbeat = std::chrono::steady_clock::now();

        while (running && !launch && !launchMovie && !launchTVShow &&
               !launchMultiplayer) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                    continue;
                }

                if (event.type == SDL_JOYBUTTONDOWN) {
                    const KiddosInput::Action inputAction =
                        KiddosInput::fromJoystickButton(event.jbutton.button);
                    if (screen == Multiplayer &&
                        inputAction == KiddosInput::Action::Up) {
                        multiplayerSession.moveSelection(-1);
                        continue;
                    }
                    if (screen == Multiplayer &&
                        inputAction == KiddosInput::Action::Down) {
                        multiplayerSession.moveSelection(1);
                        continue;
                    }
                    if (screen == Multiplayer &&
                        inputAction == KiddosInput::Action::Confirm) {
                        multiplayerSession.launchSelected();
                        continue;
                    }
                    switch (navigationController.handleAction(inputAction)) {
                        case KiddosApp::NavigationCommand::LaunchGame:
                            launch = true;
                            break;
                        case KiddosApp::NavigationCommand::LaunchMovie:
                            launchMovie = true;
                            break;
                        case KiddosApp::NavigationCommand::LaunchTVShow:
                            launchTVShow = true;
                            break;
                        case KiddosApp::NavigationCommand::Shutdown:
                            running = false;
                            break;
                        case KiddosApp::NavigationCommand::None:
                            break;
                    }
                }

                if (event.type == SDL_JOYHATMOTION) {
                    navigationController.handleHat(event.jhat.value);
                }
            }

            // Entering Play Together starts discovery; leaving it tears down
            // only KiddOS's own direct-link session and its child process.
            if (screen == Multiplayer) {
                if (!multiplayerActive) {
                    multiplayerSession.start();
                    multiplayerActive = true;
                }
            } else if (multiplayerActive) {
                multiplayerSession.stop();
                multiplayerActive = false;
            }

            if (const auto requested = multiplayerSession.takeLaunchRequest()) {
                multiplayerGame = requested;
                launchMultiplayer = true;
            }

            // Keep the hardware service informed while Now Playing is active.
            const auto heartbeatNow = std::chrono::steady_clock::now();
            if (running && screen == NowPlaying) {
                if (!hardwareMusicActive ||
                    heartbeatNow - lastMusicHeartbeat >=
                        std::chrono::seconds(5)) {
                    hardwareService.musicActive();
                    hardwareMusicActive = true;
                    lastMusicHeartbeat = heartbeatNow;
                }
            } else if (hardwareMusicActive) {
                hardwareService.musicInactive();
                hardwareMusicActive = false;
            }

            // The double Start+Select exit chord is only active in Now Playing.
            if (gamepadChordMonitor.pollDoubleChord(
                    running && screen == NowPlaying)) {
                musicWorkflow.stop();
                screen = Home;
            }

            // Apply presentation updates after a successful catalog reload.
            if (catalogRefreshController.poll(SDL_GetTicks())) {
                syncGameGrid();
                refreshGameArtwork(ui);
                refreshMediaArtwork(ui);
                updateSelectedGameText(ui, selected);

                if ((screen == SelectedGame || screen == GameInfo) &&
                    !KiddosServices::games()[selected].available) {
                    screen = Games;
                }
            }

            musicPlaybackController.advanceIfFinished(ui);
            screen = musicPlaybackController.closeIfPlaybackEnded(screen);

            if (running && !launch && !launchMovie && !launchTVShow) {
                updateBattery(ui);
                pollWifiConnection(ui);
                if (ui.wifi.needsPassword) {
                    ui.wifi.needsPassword = false;
                    if (screen == WifiSettings) {
                        ui.wifi.password.clear();
                        ui.wifi.passwordCursor = 0;
                        ui.wifi.passwordChar = 0;
                        ui.wifi.keyboardRow = 0;
                        ui.wifi.keyboardCol = 0;
                        ui.wifi.keyboardShift = false;
                        ui.wifi.keyboardSymbols = false;
                        screen = WifiPassword;
                    }
                }
                if (screen == Home) drawHome(ui, homeSelected);
                else if (screen == Multiplayer) drawMultiplayer(ui, multiplayerSession.status());
                else if (screen == Games) drawUI(ui, selected);
                else if (screen == Movies) drawMovies(ui);
                else if (screen == TVShows) drawTVShows(ui);
                else if (screen == Music) drawMusic(ui);
                else if (screen == MusicPlaylist) drawMusicPlaylist(ui);
                else if (screen == NowPlaying) drawNowPlaying(ui);
                else if (screen == SelectedGame) drawSelectedGame(ui, selected, action);
                else if (screen == GameInfo) drawGameInfo(ui);
                else if (screen == SystemMenu) drawSystemMenu(ui, menuSelected);
                else if (screen == PinEntry)
                    drawPinEntry(ui, pinScreenController.digits(), pinScreenController.position(),
                                 pinScreenController.hasError());
                else if (screen == ParentCenter)
                    drawParentCenter(ui, parentCenter.menuSelection());
                else if (screen == ParentSlots)
                    drawParentSlots(ui, parentCenter);
                else if (screen == ParentLibrary)
                    drawParentLibrary(ui, parentCenter);
                else if (screen == WifiSettings)
                    drawWifiSettings(ui);
                else if (screen == WifiPassword)
                    drawWifiPassword(ui);
                else drawShutdownConfirm(ui);
                SDL_Delay(16);
            }
        }

        if (multiplayerActive && !launchMultiplayer) {
            multiplayerSession.stop();
            multiplayerActive = false;
        }

        if (hardwareMusicActive) {
            hardwareService.musicInactive();
            hardwareMusicActive = false;
        }

        cancelWifiConnection(ui);
        std::fill(ui.wifi.password.begin(), ui.wifi.password.end(), '\0');

        if (!running)
            musicWorkflow.stop();

        closeUI(ui);
        if (running && launch && KiddosServices::games()[selected].available) {
            if (!KiddosServices::launchGame(KiddosServices::games()[selected]))
                SDL_Delay(1500);
            screen = Home;
        }
        if (running && launchTVShow) {
            if (!mediaPlaybackWorkflow.launchTVShow(
                    mediaBrowser_.tvShows.selectedRow))
                SDL_Delay(1500);
            screen = Home;
        }
        if (running && launchMovie) {
            if (!mediaPlaybackWorkflow.launchMovie(
                    mediaBrowser_.movies.selectedRow))
                SDL_Delay(1500);
            screen = Home;
        }
        if (running && launchMultiplayer && multiplayerGame) {
            const bool host =
                multiplayerSession.status().state ==
                KiddosMultiplayer::SessionState::Hosting;
            const auto hostReady = [&]() {
                if (host) multiplayerSession.markHostReady();
            };
            if (!KiddosMultiplayer::launchGame(
                    *multiplayerGame, host, hostReady))
                SDL_Delay(1500);
            screen = Multiplayer;
        }
    }

    return 0;
}
