// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "Application.hpp"
#include "ParentCenter.hpp"
#include "MusicBrowserController.hpp"
#include "MusicPlaybackController.hpp"
#include "MusicSeekGesture.hpp"
#include "PinScreenController.hpp"
#include "NavigationController.hpp"
#include "CatalogRefreshController.hpp"

#include "../input/GamepadChordMonitor.hpp"
#include "../input/HardwareControlChannel.hpp"
#include "../navigation/CollectionGrid.hpp"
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
        const auto& games = KiddosServices::games();
        KiddosUI::CollectionGrid::normalize(
            selected, static_cast<int>(games.size()));
        mediaBrowser_.games.selectedRow = selected;
        mediaBrowser_.games.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(selected);
    };
    const auto syncMediaSelections = [&]() {
        KiddosUI::CollectionGrid::normalize(
            mediaBrowser_.movies.selectedRow,
            static_cast<int>(KiddosServices::movies().size()));
        mediaBrowser_.movies.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(
                mediaBrowser_.movies.selectedRow);
        KiddosUI::CollectionGrid::normalize(
            mediaBrowser_.music.selectedRow,
            static_cast<int>(KiddosServices::musicPlaylists().size()));
        mediaBrowser_.music.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(
                mediaBrowser_.music.selectedRow);
        KiddosUI::CollectionGrid::normalize(
            mediaBrowser_.tvShows.selectedRow,
            static_cast<int>(KiddosServices::tvShows().size()));
        mediaBrowser_.tvShows.scrollOffset =
            KiddosUI::CollectionGrid::pageStart(
                mediaBrowser_.tvShows.selectedRow);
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
    KiddosControl::HardwareControlChannel hardwareControls;
    if (!hardwareControls.open())
        std::fprintf(stderr, "KiddOS: hardware control events unavailable.\n");
    if (!parentCenter.initialize())
        std::fprintf(stderr, "KiddOS: native Parent Center slots unavailable or invalid.\n");
    musicPlaybackController.setPlaybackOptions(
        parentCenter.musicShuffle(), parentCenter.musicRepeatPlaylist());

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
        syncMediaSelections();
        UI ui;
        if (!openUI(ui)) return 1;
        ui.mediaBrowser = &mediaBrowser_;
        refreshGameArtwork(ui);
        refreshMediaArtwork(ui);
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
        auto lastMusicProgressUpdate = std::chrono::steady_clock::now();
        KiddosApp::MusicSeekGesture musicSeekGesture;

        while (running && !launch && !launchMovie && !launchTVShow) {
            KiddosControl::Event controlEvent;
            while (hardwareControls.receive(controlEvent)) {
                if (controlEvent.kind == KiddosControl::EventKind::Home) {
                    const bool protectedScreen =
                        screen == PinEntry || screen == ParentCenter ||
                        screen == ParentSlots || screen == ParentLibrary ||
                        screen == ParentAudio || screen == ParentGameProgress ||
                        screen == ParentGameAssistance ||
                        screen == ConfirmGameProgressReset ||
                        screen == WifiSettings || screen == WifiPassword ||
                        screen == ConfirmShutdown;
                    if (protectedScreen) {
                        ui.hardwareNotice = "USE B TO LEAVE PARENT SETTINGS";
                        ui.hardwareNoticeUntil = SDL_GetTicks() + 1600;
                    } else {
                        if (screen == NowPlaying)
                            musicPlaybackController.stopAndRemember(ui);
                        screen = Home;
                        ui.hardwareNotice = "HOME";
                        ui.hardwareNoticeUntil = SDL_GetTicks() + 1000;
                    }
                } else if (controlEvent.kind ==
                           KiddosControl::EventKind::Brightness) {
                    ui.hardwareNotice = "BRIGHTNESS " +
                        std::to_string(controlEvent.value) + "%";
                    ui.hardwareNoticeUntil = SDL_GetTicks() + 1300;
                } else if (controlEvent.kind ==
                           KiddosControl::EventKind::Audio) {
                    ui.hardwareNotice = controlEvent.muted
                        ? "MUTED"
                        : "VOLUME " + std::to_string(controlEvent.value) + "%";
                    ui.hardwareNoticeUntil = SDL_GetTicks() + 1300;
                }
            }

            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                    continue;
                }

                if (event.type == SDL_JOYBUTTONDOWN) {
                    if (screen == NowPlaying &&
                        (event.jbutton.button == 10 ||
                         event.jbutton.button == 11)) {
                        musicSeekGesture.press(
                            event.jbutton.button == 10 ? -1 : 1,
                            KiddosApp::MusicSeekGesture::Clock::now());
                        continue;
                    }
                    const KiddosInput::Action inputAction =
                        KiddosInput::fromJoystickButton(event.jbutton.button);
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

                if (event.type == SDL_JOYBUTTONUP &&
                    (event.jbutton.button == 10 ||
                     event.jbutton.button == 11) &&
                    screen == NowPlaying) {
                    const auto action = musicSeekGesture.release(
                        KiddosApp::MusicSeekGesture::Clock::now());
                    if (action == KiddosApp::MusicSeekGesture::Action::PreviousTrack)
                        musicPlaybackController.previousTrack(ui);
                    else if (action == KiddosApp::MusicSeekGesture::Action::NextTrack)
                        musicPlaybackController.nextTrack(ui);
                    continue;
                }

                if (event.type == SDL_JOYHATMOTION) {
                    navigationController.handleHat(event.jhat.value);
                }
            }

            if (screen != NowPlaying) {
                musicSeekGesture.cancel();
            } else {
                const auto action = musicSeekGesture.poll(
                    KiddosApp::MusicSeekGesture::Clock::now());
                if (action == KiddosApp::MusicSeekGesture::Action::SeekBackward &&
                    musicPlaybackController.seek(-5.0))
                    musicPlaybackController.updateProgress(ui);
                else if (action == KiddosApp::MusicSeekGesture::Action::SeekForward &&
                         musicPlaybackController.seek(5.0))
                    musicPlaybackController.updateProgress(ui);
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
                if (heartbeatNow - lastMusicProgressUpdate >=
                    std::chrono::seconds(1)) {
                    musicPlaybackController.updateProgress(ui);
                    lastMusicProgressUpdate = heartbeatNow;
                }
            } else if (hardwareMusicActive) {
                hardwareService.musicInactive();
                hardwareMusicActive = false;
            }

            // The double Start+Select exit chord is only active in Now Playing.
            if (gamepadChordMonitor.pollDoubleChord(
                    running && screen == NowPlaying)) {
                musicPlaybackController.stopAndRemember(ui);
                screen = Home;
            }

            // Apply presentation updates after a successful catalog reload.
            if (catalogRefreshController.poll(SDL_GetTicks())) {
                syncGameGrid();
                syncMediaSelections();
                refreshGameArtwork(ui);
                refreshMediaArtwork(ui);
                updateSelectedGameText(ui, selected);

                const auto& games = KiddosServices::games();
                if ((screen == SelectedGame || screen == GameInfo) &&
                    (selected < 0 || selected >= static_cast<int>(games.size()) ||
                     !games[static_cast<std::size_t>(selected)].available))
                    screen = Games;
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
                ui.homeChooseMode[0] = parentCenter.playModeFor(
                    KiddosLibrary::Category::Games) ==
                    KiddosLibrary::PlayMode::Choose;
                ui.homeChooseMode[1] = parentCenter.playModeFor(
                    KiddosLibrary::Category::Movies) ==
                    KiddosLibrary::PlayMode::Choose;
                ui.homeChooseMode[2] = parentCenter.playModeFor(
                    KiddosLibrary::Category::Music) ==
                    KiddosLibrary::PlayMode::Choose;
                ui.homeChooseMode[3] = parentCenter.playModeFor(
                    KiddosLibrary::Category::TVShows) ==
                    KiddosLibrary::PlayMode::Choose;

                musicPlaybackController.setPlaybackOptions(
                    parentCenter.musicShuffle(),
                    parentCenter.musicRepeatPlaylist());

                if (screen == Home) drawHome(ui, homeSelected);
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
                else if (screen == ParentGameProgress)
                    drawParentGameProgress(ui, parentCenter);
                else if (screen == ParentGameAssistance)
                    drawParentGameAssistance(ui, parentCenter);
                else if (screen == ConfirmGameProgressReset)
                    drawParentGameProgressResetConfirm(ui, parentCenter);
                else if (screen == ParentAudio)
                    drawParentAudio(ui, parentCenter.audioMaximum());
                else if (screen == WifiSettings)
                    drawWifiSettings(ui);
                else if (screen == WifiPassword)
                    drawWifiPassword(ui);
                else drawShutdownConfirm(ui);
                SDL_Delay(screen == NowPlaying ? 50 : 16);
            }
        }

        if (hardwareMusicActive) {
            hardwareService.musicInactive();
            hardwareMusicActive = false;
        }

        cancelWifiConnection(ui);
        std::fill(ui.wifi.password.begin(), ui.wifi.password.end(), '\0');

        if (!running) {
            musicPlaybackController.stopAndRemember(ui);
        }

        closeUI(ui);
        if (running && launch && selected >= 0 &&
            selected < static_cast<int>(KiddosServices::games().size()) &&
            KiddosServices::games()[static_cast<std::size_t>(selected)].available) {
            if (!KiddosServices::launchGame(
                    KiddosServices::games()[selected], hardwareControls))
                SDL_Delay(1500);
            screen = Home;
        }
        if (running && launchTVShow) {
            if (!mediaPlaybackWorkflow.launchTVShow(
                    mediaBrowser_.tvShows.selectedRow, hardwareControls))
                SDL_Delay(1500);
            screen = Home;
        }
        if (running && launchMovie) {
            if (!mediaPlaybackWorkflow.launchMovie(
                    mediaBrowser_.movies.selectedRow, hardwareControls))
                SDL_Delay(1500);
            screen = Home;
        }
    }

    return 0;
}
