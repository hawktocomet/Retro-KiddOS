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
#include "../input/HardwareControlChannel.hpp"
#include "../input/MusicStartGate.hpp"
#include "../navigation/CollectionGrid.hpp"
#include "../services/HardwareServiceClient.hpp"
#include "../services/DeviceInfoService.hpp"
#include "../../shared/MusicPocketPolicy.hpp"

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
    musicPlaybackController.setLegacyPlaybackDefaults(
        parentCenter.musicShuffle());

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
        bool musicPocketed = false;
        KiddosServices::DeviceInformation deviceInformation;
        bool deviceInformationRead = false;
        std::uint32_t deviceInfoRefreshAt = 0;
        std::uint32_t parentLastActivity = SDL_GetTicks();
        const auto isParentSessionScreen = [](Screen destination) {
            return destination == PinEntry || destination == ParentCenter ||
                destination == ParentSlots || destination == ParentLibrary ||
                destination == ParentItemList || destination == ParentContentOrder ||
                destination == ParentSystemVisualStyles || destination == ParentAudio ||
                destination == ParentGameProgress ||
                destination == ParentGameAssistance ||
                destination == ConfirmGameProgressReset ||
                destination == ParentAppearance || destination == ParentDeviceInfo ||
                destination == WifiSettings || destination == WifiPassword ||
                destination == ConfirmForgetWifi;
        };
        KiddosInput::MusicStartGate musicStartGate;
        auto lastMusicHeartbeat = std::chrono::steady_clock::now();
        auto lastMusicProgressUpdate = std::chrono::steady_clock::now();

        while (running && !launch && !launchMovie && !launchTVShow) {
            KiddosControl::Event controlEvent;
            while (hardwareControls.receive(controlEvent)) {
                if (controlEvent.kind == KiddosControl::EventKind::Home) {
                    const bool protectedScreen =
                        screen == PinEntry || screen == ParentCenter ||
                        screen == ParentSlots || screen == ParentLibrary ||
                        screen == ParentItemList || screen == ParentContentOrder ||
                        screen == ParentSystemVisualStyles ||
                        screen == ParentAudio || screen == ParentGameProgress ||
                        screen == ParentGameAssistance ||
                        screen == ConfirmGameProgressReset ||
                        screen == ParentAppearance || screen == ParentDeviceInfo ||
                        screen == WifiSettings || screen == WifiPassword ||
                        screen == ConfirmForgetWifi || screen == ConfirmShutdown;
                    if (protectedScreen) {
                        ui.hardwareNotice = "USE B TO LEAVE PARENT SETTINGS";
                        ui.hardwareNoticeUntil = SDL_GetTicks() + 1600;
                    } else {
                        if (screen == NowPlaying || screen == MusicPlaylist)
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
                } else if (controlEvent.kind ==
                           KiddosControl::EventKind::Pocket) {
                    const bool enteringPocket =
                        !musicPocketed && controlEvent.value != 0;
                    const bool leavingPocket =
                        musicPocketed && controlEvent.value == 0;
                    musicPocketed = controlEvent.value != 0;
                    if (enteringPocket || leavingPocket) {
                        gamepadChordMonitor.setPocketLocked(musicPocketed);
                        musicStartGate.cancel();
                        // Discard controls queued before either lock edge;
                        // the chord monitor drains its separate evdev input.
                        SDL_FlushEvent(SDL_JOYBUTTONDOWN);
                        SDL_FlushEvent(SDL_JOYHATMOTION);
                    }
                }
            }

            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) {
                    running = false;
                    continue;
                }

                if (event.type == SDL_JOYBUTTONDOWN) {
                    const bool onMusicScreen =
                        screen == NowPlaying || screen == MusicPlaylist;
                    if (musicPocketed &&
                        (!onMusicScreen ||
                         !KiddosControl::MusicPocketPolicy::
                             allowsJoystickButton(true,
                                                  event.jbutton.button)))
                        continue;
                    const bool wasParentSession = isParentSessionScreen(screen);
                    if (wasParentSession)
                        parentLastActivity = SDL_GetTicks();
                    const KiddosInput::Action inputAction =
                        KiddosInput::fromJoystickButton(event.jbutton.button);
                    if (inputAction == KiddosInput::Action::Start &&
                        screen == NowPlaying) {
                        musicStartGate.request(
                            KiddosInput::MusicStartGate::Clock::now());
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
                    if (!wasParentSession && isParentSessionScreen(screen))
                        parentLastActivity = SDL_GetTicks();
                }

                if (event.type == SDL_JOYHATMOTION) {
                    if (!KiddosControl::MusicPocketPolicy::
                            allowsHatMotion(musicPocketed))
                        continue;
                    if (isParentSessionScreen(screen))
                        parentLastActivity = SDL_GetTicks();
                    navigationController.handleHat(event.jhat.value);
                }
            }

            // Keep the hardware service informed while Now Playing is active.
            const auto heartbeatNow = std::chrono::steady_clock::now();
            const bool musicScreen =
                screen == NowPlaying || screen == MusicPlaylist;
            if (running && musicScreen) {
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

            const bool parentSessionActive = isParentSessionScreen(screen);
            if (parentSessionActive && SDL_TICKS_PASSED(
                    SDL_GetTicks(), parentLastActivity + 5U * 60U * 1000U)) {
                screen = Home;
                ui.hardwareNotice = "PARENT CENTER LOCKED AFTER INACTIVITY";
                ui.hardwareNoticeUntil = SDL_GetTicks() + 2200;
            }

            // Pocket lock blocks the exit chord; unlocking drains pending
            // events and requires a fresh post-unlock chord.
            const bool musicChordExit = gamepadChordMonitor.pollDoubleChord(
                running && !musicPocketed &&
                    (screen == NowPlaying || screen == MusicPlaylist));
            const bool musicChordActivated =
                gamepadChordMonitor.consumeChordActivation();
            if (musicChordExit) {
                musicStartGate.cancel();
                musicPlaybackController.stopAndRemember(ui);
                screen = Home;
            } else if (musicChordActivated || screen != NowPlaying) {
                musicStartGate.cancel();
            } else if (musicStartGate.consumeIfReady(
                           KiddosInput::MusicStartGate::Clock::now())) {
                navigationController.handleAction(KiddosInput::Action::Start);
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

            const bool trackAdvanced =
                musicPlaybackController.advanceIfFinished(ui);
            if (trackAdvanced && screen == MusicPlaylist) {
                refreshMusicTrackList(ui,
                    musicPlaybackController.currentPlaylistIndex(),
                    ui.musicTrackScroll.cacheStart(SDL_GetTicks()),
                    musicPlaybackController.currentTrackIndex());
            }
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
                ui.homeAvailable[0] = !KiddosServices::games().empty();
                ui.homeAvailable[1] = !KiddosServices::movies().empty();
                ui.homeAvailable[2] = !KiddosServices::musicPlaylists().empty();
                ui.homeAvailable[3] = !KiddosServices::tvShows().empty();

                ui.musicShuffleEnabled =
                    musicPlaybackController.shuffleEnabled();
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
                else if (screen == ParentItemList)
                    drawParentItemList(ui, parentCenter);
                else if (screen == ParentGameProgress)
                    drawParentGameProgress(ui, parentCenter);
                else if (screen == ParentGameAssistance)
                    drawParentGameAssistance(ui, parentCenter);
                else if (screen == ConfirmGameProgressReset)
                    drawParentGameProgressResetConfirm(ui, parentCenter);
                else if (screen == ParentAudio)
                    drawParentAudio(ui, parentCenter.audioMaximum(),
                        parentCenter.brightnessMaximum(),
                        parentCenter.deviceSettingSelection());
                else if (screen == ParentAppearance)
                    drawParentAppearance(ui);
                else if (screen == ParentDeviceInfo) {
                    const std::uint32_t now = SDL_GetTicks();
                    if (!deviceInformationRead ||
                        SDL_TICKS_PASSED(now, deviceInfoRefreshAt)) {
                        deviceInformation =
                            KiddosServices::readDeviceInformation();
                        deviceInformationRead = true;
                        deviceInfoRefreshAt = now + 30000U;
                    }
                    drawParentDeviceInfo(ui, deviceInformation);
                } else if (screen == ParentContentOrder)
                    drawParentContentOrder(ui, parentCenter);
                else if (screen == ParentSystemVisualStyles)
                    drawParentSystemVisualStyles(ui, parentCenter);
                else if (screen == WifiSettings)
                    drawWifiSettings(ui);
                else if (screen == WifiPassword)
                    drawWifiPassword(ui);
                else if (screen == ConfirmForgetWifi)
                    drawWifiForgetConfirm(ui);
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
