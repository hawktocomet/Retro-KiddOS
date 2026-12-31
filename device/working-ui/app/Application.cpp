// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "Application.hpp"
#include "ParentCenter.hpp"
#include "MusicBrowserController.hpp"
#include "MusicPlaybackController.hpp"
#include "PinScreenController.hpp"
#include "NavigationController.hpp"
#include "CatalogRefreshController.hpp"
#include "ShutdownSignal.hpp"

#include "../input/HardwareControlChannel.hpp"
#include "../input/SelectHoldMonitor.hpp"
#include "../navigation/CollectionGrid.hpp"
#include "../services/HardwareServiceClient.hpp"
#include "../services/BatteryService.hpp"
#include "../services/DeviceInfoService.hpp"
#include "../services/JoystickHotplug.hpp"
#include "../../shared/MusicPocketPolicy.hpp"

#include <SDL.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <future>
#include <string>
#include <time.h>

#include "../ui/UI.hpp"
#include "../security/PinWorkflow.hpp"
#include "../security/pin_store.h"
#include "../services/GameCatalog.hpp"
#include "../services/CatalogLoader.hpp"
#include "../services/GameLauncher.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/TVShowCatalog.hpp"
#include "../services/MediaPlaybackWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicWorkflow.hpp"
#include "../services/PowerService.hpp"
#include "../services/LibraryData.hpp"
#include "../services/WifiService.hpp"
#include <filesystem>
#include <vector>

namespace {

long long bootMonotonicMilliseconds() {
    timespec now{};
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return -1;
    return static_cast<long long>(now.tv_sec) * 1000LL +
        static_cast<long long>(now.tv_nsec / 1000000L);
}

void logBootTiming(const char* phase) {
    std::fprintf(stderr,
        "KiddOS: boot-timing phase=%s monotonic_ms=%lld\n",
        phase, bootMonotonicMilliseconds());
}

} // namespace

Application::Application()
    : pinWorkflow_(std::make_unique<KiddosPin::PinWorkflow>(
          "/storage/.config/kiddos")),
      musicWorkflow_(std::make_unique<KiddosServices::MusicWorkflow>()),
      mediaPlaybackWorkflow_(std::make_unique<KiddosServices::MediaPlaybackWorkflow>()) {}

Application::~Application() = default;

int Application::run() {
    using namespace KiddosNavigation;
    logBootTiming("application-entry");
    logBootTiming("home-initial-battery-read-start");
    auto initialBatteryRead = std::async(std::launch::async, [] {
        logBootTiming("home-battery-probe-start");
        const auto reading = KiddosServices::readBattery();
        logBootTiming("home-battery-probe-finish");
        return reading;
    });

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

    KiddosInput::SelectHoldMonitor selectHoldMonitor;
    bool suppressInputUntilReleased = false;
    KiddosServices::HardwareServiceClient hardwareService;
    KiddosControl::HardwareControlChannel hardwareControls;
    if (!hardwareControls.open())
        std::fprintf(stderr, "KiddOS: hardware control events unavailable.\n");
    if (!KiddosPin::initializePinStore("/storage/.config/kiddos")) {
        std::fprintf(stderr,
                     "KiddOS: PIN store initialization failed; refusing to start.\n");
        return 1;
    }

    // Catalogs outlive the SDL renderer; do not rescan the SD card on every
    // return from a full-screen player. The refresh controller below still
    // reloads all categories when the slot or experience config changes.
    KiddosApp::CatalogRefreshController catalogRefreshController;
    auto homeReturnStarted = std::chrono::steady_clock::time_point{};
    KiddosServices::WifiSessionModel wifiSession;
    KiddosServices::WifiMediaLaunchHandoff wifiMediaHandoff;
    bool wifiResumeAfterMedia = false;
    bool firstInteractiveHomeFrame = true;
    while (running && !KiddosApp::terminationRequested) {
        UI ui;
        ui.wifi.session = wifiSession;
        const bool initialUI = firstInteractiveHomeFrame;
        if (initialUI) {
            logBootTiming("catalog-work-start");
            auto catalogScan = std::async(std::launch::async, [&parentCenter] {
                logBootTiming("catalog-batch-start");
                if (parentCenter.initialize())
                    logBootTiming("catalog-batch-complete");
                else
                    std::fprintf(stderr,
                        "KiddOS: native Parent Center slots unavailable or invalid.\n");
                logBootTiming("catalog-publish-start");
                const bool loaded = parentCenter.ready()
                    ? KiddosServices::loadAllCatalogs(
                        parentCenter.initialCatalogs())
                    : KiddosServices::loadAllCatalogs();
                logBootTiming("catalog-work-complete");
                return loaded;
            });
            logBootTiming("ui-initialization-start");
            if (!openUI(ui, false, initialUI)) return 1;
            logBootTiming("ui-initialization-complete");
            if (!catalogScan.get()) {
                std::fprintf(stderr,
                    "KiddOS: game catalog load failed; refusing to open carousel.\n");
                closeUI(ui);
                return 1;
            }
            logBootTiming("catalog-scan-joined");
            const KiddosServices::BatteryReading initialBattery =
                initialBatteryRead.get();
            if (initialBattery.capacityValid)
                ui.status.batteryPercent = initialBattery.percent;
            ui.status.externalPower = initialBattery.externalPower;
            ui.status.lastPoll = SDL_GetTicks();
            logBootTiming("home-initial-battery-read-ready");
            musicPlaybackController.setLegacyPlaybackDefaults(
                parentCenter.musicShuffle());
            syncGameGrid();
            syncMediaSelections();
        } else if (!openUI(ui, false)) {
            return 1;
        }
        if (wifiResumeAfterMedia) {
            resumeWifiAfterMediaLaunch(ui, wifiMediaHandoff);
            wifiResumeAfterMedia = false;
        }
        ui.mediaBrowser = &mediaBrowser_;
        // Home needs one image per category; build gallery textures on entry.
        if (initialUI) logBootTiming("home-artwork-start");
        refreshHomeArtwork(ui);
        if (initialUI) logBootTiming("home-artwork-complete");
        updateSelectedGameText(ui, selected);
        if (initialUI) logBootTiming("home-content-ready");

        // Restore Now Playing resources after UI recreation.
        musicPlaybackController.restoreUI(ui);

        // SDL's tick epoch can restart after SDL_Quit. Re-arm the timer,
        // retaining the last known file stamps across full-screen playback.
        catalogRefreshController.resume(SDL_GetTicks());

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
                destination == ParentSystemVisualStyles ||
                destination == ParentMediaDisplay || destination == ParentAudio ||
                destination == ParentGameProgress ||
                destination == ConfirmGameProgressReset ||
                destination == ParentAppearance || destination == ParentDeviceInfo ||
                destination == WifiSettings || destination == WifiPassword ||
                destination == ConfirmForgetWifi;
        };
        auto lastMusicHeartbeat = std::chrono::steady_clock::now();
        auto lastMusicProgressUpdate = std::chrono::steady_clock::now();
        auto lastMusicCheckpoint = std::chrono::steady_clock::now();
        if (initialUI) logBootTiming("home-first-loop-ready");

        while (running && !launch && !launchMovie && !launchTVShow) {
            if (KiddosApp::terminationRequested) {
                running = false;
                break;
            }
            bool pocketTransitioned = false;
            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-input-poll-start");
            KiddosControl::Event controlEvent;
            while (hardwareControls.receive(controlEvent)) {
                if (ui.systemControlOverlay.update(controlEvent,
                        KiddosUI::SystemControlOverlay::Clock::now())) {
                    // Hardware service already applied the actual adjustment.
                } else if (controlEvent.kind == KiddosControl::EventKind::Pocket) {
                    const bool nextPocketed = controlEvent.value != 0;
                    if (nextPocketed != musicPocketed) {
                        musicPocketed = nextPocketed;
                        ui.musicPocketed = musicPocketed;
                        pocketTransitioned = true;
                        selectHoldMonitor.resetHold();
                        ui.selectHoldOverlayActive = false;
                        ui.selectHoldOverlayPercent = 0;
                        SDL_FlushEvent(SDL_JOYBUTTONDOWN);
                        SDL_FlushEvent(SDL_JOYBUTTONUP);
                        SDL_FlushEvent(SDL_JOYHATMOTION);
                    }
                }
            }

            const auto holdNow = KiddosInput::SelectHoldPolicy::Clock::now();
            const bool selectHoldEnabled =
                KiddosControl::MusicPocketPolicy::allowsSelectHold(
                    musicPocketed) && !pocketTransitioned;
            const bool selectHomeRequested = selectHoldMonitor.pollHomeRequest(
                holdNow, selectHoldEnabled);
            if (selectHomeRequested) {
                homeReturnStarted = std::chrono::steady_clock::now();
                navigationController.returnHomeFromSelectHold();
                suppressInputUntilReleased = true;
                SDL_FlushEvent(SDL_JOYBUTTONDOWN);
                SDL_FlushEvent(SDL_JOYBUTTONUP);
                SDL_FlushEvent(SDL_JOYHATMOTION);
                ui.hardwareNotice = "HOME";
                ui.hardwareNoticeUntil = SDL_GetTicks() + 850;
            }
            const auto holdOverlay = selectHoldMonitor.overlayState(
                holdNow, selectHoldEnabled);
            ui.selectHoldOverlayActive = holdOverlay.visible &&
                !selectHomeRequested && !suppressInputUntilReleased;
            ui.selectHoldOverlayPercent = ui.selectHoldOverlayActive
                ? holdOverlay.percent : 0;
            if (suppressInputUntilReleased &&
                !selectHoldMonitor.anyButtonDown())
                suppressInputUntilReleased = false;

            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_JOYDEVICEADDED ||
                    event.type == SDL_JOYDEVICEREMOVED) {
                    const auto hotplug =
                        KiddosServices::handleJoystickHotplug(event, ui.joystick);
                    if (hotplug ==
                            KiddosServices::JoystickHotplugResult::Connected) {
                        std::fprintf(stderr,
                            "KiddOS: controller connected after startup: %s\n",
                            SDL_JoystickName(ui.joystick));
                    } else if (hotplug ==
                               KiddosServices::JoystickHotplugResult::Disconnected) {
                        std::fprintf(stderr,
                            "KiddOS: controller disconnected; active controller %s\n",
                            ui.joystick ? SDL_JoystickName(ui.joystick) : "none");
                    }
                    continue;
                }
                if (event.type == SDL_QUIT) {
                    running = false;
                    continue;
                }

                if (event.type == SDL_JOYBUTTONDOWN) {
                    if (selectHoldMonitor.selectDown() ||
                        suppressInputUntilReleased)
                        continue;
                    const bool onMusicScreen =
                        screen == NowPlaying || screen == MusicPlaylist;
                    if (musicPocketed &&
                        (!onMusicScreen ||
                         !KiddosControl::MusicPocketPolicy::
                             allowsJoystickButton(true,
                                                  event.jbutton.button)))
                        continue;
                    const bool wasParentSession = isParentSessionScreen(screen);
                    const bool wasMusicPlayback =
                        screen == NowPlaying || screen == MusicPlaylist;
                    if (wasParentSession)
                        parentLastActivity = SDL_GetTicks();
                    const KiddosInput::Action inputAction =
                        KiddosInput::fromJoystickButton(event.jbutton.button);
                    if (screen == WifiSettings) {
                        KiddosServices::recordWifiDiagnostic(
                            "controller-raw event=joystick-button-down button=" +
                            std::to_string(event.jbutton.button) +
                            " mapped-action=" +
                            std::to_string(static_cast<int>(inputAction)));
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
                    if (wasMusicPlayback &&
                        inputAction == KiddosInput::Action::Back &&
                        screen == Home) {
                        suppressInputUntilReleased = true;
                        SDL_FlushEvent(SDL_JOYBUTTONDOWN);
                        SDL_FlushEvent(SDL_JOYHATMOTION);
                    }
                    if (!wasParentSession && isParentSessionScreen(screen))
                        parentLastActivity = SDL_GetTicks();
                }

                if (event.type == SDL_JOYHATMOTION) {
                    if (selectHoldMonitor.selectDown() ||
                        suppressInputUntilReleased)
                        continue;
                    if (!KiddosControl::MusicPocketPolicy::
                            allowsHatMotion(musicPocketed))
                        continue;
                    if (isParentSessionScreen(screen))
                        parentLastActivity = SDL_GetTicks();
                    navigationController.handleHat(event.jhat.value);
                }
            }
            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-input-poll-ready");

            // Keep the hardware service informed while Now Playing is active.
            const auto heartbeatNow = std::chrono::steady_clock::now();
            if (running && heartbeatNow - lastMusicCheckpoint >=
                    std::chrono::seconds(5)) {
                (void)musicPlaybackController.checkpointProgress();
                lastMusicCheckpoint = heartbeatNow;
            }
            const bool musicScreen =
                screen == NowPlaying || screen == MusicPlaylist;
            const bool hardwareMusicSession =
                KiddosControl::MusicPocketPolicy::needsServiceSession(
                    musicScreen, musicPocketed, running);
            if (hardwareMusicSession) {
                if (!hardwareMusicActive ||
                    heartbeatNow - lastMusicHeartbeat >=
                        std::chrono::seconds(5)) {
                    hardwareService.musicActive();
                    hardwareMusicActive = true;
                    lastMusicHeartbeat = heartbeatNow;
                }
                if (musicScreen && heartbeatNow - lastMusicProgressUpdate >=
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

            // Apply presentation updates after a successful catalog reload.
            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-catalog-refresh-start");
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
            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-catalog-refresh-ready");

            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-playback-update-start");
            const bool trackAdvanced =
                musicPlaybackController.advanceIfFinished(ui);
            if (trackAdvanced && screen == MusicPlaylist) {
                refreshMusicTrackList(ui,
                    musicPlaybackController.currentPlaylistIndex(),
                    ui.musicTrackScroll.cacheStart(SDL_GetTicks()),
                    musicPlaybackController.currentTrackIndex());
            }
            screen = musicPlaybackController.closeIfPlaybackEnded(screen);
            if (firstInteractiveHomeFrame)
                logBootTiming("home-first-playback-update-ready");

            if (running && !launch && !launchMovie && !launchTVShow) {
                if (firstInteractiveHomeFrame)
                    logBootTiming("home-first-status-poll-start");
                updateBattery(ui);
                pollWifiConnection(ui);
                pollWifiServices(ui);
                if (firstInteractiveHomeFrame)
                    logBootTiming("home-first-status-poll-ready");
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
                if (firstInteractiveHomeFrame)
                    logBootTiming("home-first-state-publish-ready");
                if (screen == Home) {
                    if (firstInteractiveHomeFrame)
                        logBootTiming("home-first-draw-start");
                    drawHome(ui, homeSelected);
                    if (firstInteractiveHomeFrame) {
                        logBootTiming("home-first-draw-finish");
                        logBootTiming("first-interactive-home-frame");
                        firstInteractiveHomeFrame = false;
                    }
                    if (homeReturnStarted != std::chrono::steady_clock::time_point{}) {
                        const auto elapsed = std::chrono::duration_cast<
                            std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - homeReturnStarted);
                        std::printf("KiddOS: Home presentation took %lld ms\n",
                                    static_cast<long long>(elapsed.count()));
                        homeReturnStarted = {};
                    }
                }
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
                else if (screen == ParentCenter) {
                    if (!ensureParentCenterIcons(ui)) {
                        closeUI(ui);
                        return 1;
                    }
                    drawParentCenter(ui, parentCenter.menuSelection());
                }
                else if (screen == ParentSlots)
                    drawParentSlots(ui, parentCenter);
                else if (screen == ParentLibrary)
                    drawParentLibrary(ui, parentCenter);
                else if (screen == ParentItemList)
                    drawParentItemList(ui, parentCenter);
                else if (screen == ParentGameProgress)
                    drawParentGameProgress(ui, parentCenter);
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
                else if (screen == ParentMediaDisplay)
                    drawParentMediaDisplay(ui, parentCenter);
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

        const bool wifiConnectionWasActive = ui.wifi.connection.pid > 0;
        const bool returningFromMedia = launch || launchMovie || launchTVShow;
        if (returningFromMedia) {
            wifiMediaHandoff =
                KiddosServices::captureWifiMediaLaunchHandoff(
                    ui.wifi.session, ui.wifi.pendingPowerRequest,
                    ui.wifi.pendingPowerEnabled,
                    ui.wifi.serviceStartup.pid > 0);
            wifiResumeAfterMedia = true;
            KiddosServices::recordWifiDiagnostic(
                std::string("media-handoff radio-target=") +
                (wifiMediaHandoff.requestedEnabled ? "on" : "off") +
                " managed=" +
                (wifiMediaHandoff.radioWasManaged ? "yes" : "no") +
                " services-ready=" +
                (wifiMediaHandoff.servicesWereReady ? "yes" : "no") +
                " startup-in-flight=" +
                (wifiMediaHandoff.serviceStartupWasInFlight ? "yes" : "no"));
        }
        cancelWifiConnection(ui);
        cancelWifiServices(ui);
        if (wifiConnectionWasActive)
            ui.wifi.session.connectionCancelled();
        wifiSession = ui.wifi.session;
        std::fill(ui.wifi.password.begin(), ui.wifi.password.end(), '\0');

        if (!running || KiddosApp::terminationRequested) {
            running = false;
            musicPlaybackController.stopAndRemember(ui);
        }

        // closeUI clears the UI aggregate, including its theme palette. Keep
        // the selected theme for RetroArch's separately rendered hold-card.
        const KiddosThemePalette gameLaunchTheme = ui.palette;
        closeUI(ui);
        if (running && launch && selected >= 0 &&
            selected < static_cast<int>(KiddosServices::games().size()) &&
            KiddosServices::games()[static_cast<std::size_t>(selected)].available) {
            if (!KiddosServices::launchGame(
                    KiddosServices::games()[selected], hardwareControls,
                    selectHoldMonitor, gameLaunchTheme))
                SDL_Delay(1500);
            homeReturnStarted = std::chrono::steady_clock::now();
            screen = Home;
            suppressInputUntilReleased = true;
            SDL_FlushEvent(SDL_JOYBUTTONDOWN);
            SDL_FlushEvent(SDL_JOYBUTTONUP);
            SDL_FlushEvent(SDL_JOYHATMOTION);
        }
        if (running && launchTVShow) {
            if (!mediaPlaybackWorkflow.launchTVShow(
                    mediaBrowser_.tvShows.selectedRow, hardwareControls,
                    selectHoldMonitor))
                SDL_Delay(1500);
            homeReturnStarted = std::chrono::steady_clock::now();
            screen = Home;
            suppressInputUntilReleased = true;
            SDL_FlushEvent(SDL_JOYBUTTONDOWN);
            SDL_FlushEvent(SDL_JOYBUTTONUP);
            SDL_FlushEvent(SDL_JOYHATMOTION);
        }
        if (running && launchMovie) {
            if (!mediaPlaybackWorkflow.launchMovie(
                    mediaBrowser_.movies.selectedRow, hardwareControls,
                    selectHoldMonitor))
                SDL_Delay(1500);
            homeReturnStarted = std::chrono::steady_clock::now();
            screen = Home;
            suppressInputUntilReleased = true;
            SDL_FlushEvent(SDL_JOYBUTTONDOWN);
            SDL_FlushEvent(SDL_JOYBUTTONUP);
            SDL_FlushEvent(SDL_JOYHATMOTION);
        }
    }

    return 0;
}
