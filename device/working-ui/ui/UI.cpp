// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "UI.hpp"
#include "SelectHoldOverlay.hpp"
#include "RoundedRectCoverage.hpp"
#include "../services/ThemeSettingsStore.hpp"
#include "ArtworkGrid.hpp"
#include "HomeHeaderLayout.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicArtworkResolver.hpp"
#include "../services/MusicMetadataReader.hpp"
#include "../screens/MusicTrackTextLayout.hpp"


#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <chrono>
#include <string>
#include <thread>
#include <time.h>

#include "../services/GameCatalog.hpp"
#include "../services/BatteryService.hpp"
#include "../services/WifiService.hpp"
#include "../services/WifiPowerPreferenceStore.hpp"
#include "../services/RuntimePaths.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/TVShowCatalog.hpp"

static const char* FONT = "/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf";

static void logUIStartupTiming(bool enabled, const char* phase) {
    if (!enabled) return;
    timespec now{};
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return;
    const long long milliseconds = static_cast<long long>(now.tv_sec) * 1000LL +
        static_cast<long long>(now.tv_nsec / 1000000L);
    std::fprintf(stderr,
        "KiddOS: boot-timing phase=%s monotonic_ms=%lld\n",
        phase, milliseconds);
}


static SDL_Texture* createHomeSelectionFrame(SDL_Renderer* renderer) {
    constexpr int width = 358;
    constexpr int height = 320;
    constexpr int samples = 4;

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) {
        std::fprintf(stderr, "KiddOS: Selection surface failed: %s\n",
                     SDL_GetError());
        return nullptr;
    }

    SDL_FillRect(surface, nullptr,
                 SDL_MapRGBA(surface->format, 0, 0, 0, 0));

    if (SDL_MUSTLOCK(surface) && SDL_LockSurface(surface) != 0) {
        std::fprintf(stderr, "KiddOS: Selection surface lock failed: %s\n",
                     SDL_GetError());
        SDL_FreeSurface(surface);
        return nullptr;
    }

    for (int y = 0; y < height; ++y) {
        auto* row = reinterpret_cast<Uint32*>(
            static_cast<Uint8*>(surface->pixels) + y * surface->pitch);

        for (int x = 0; x < width; ++x) {
            int coverage = 0;
            for (int sy = 0; sy < samples; ++sy) {
                for (int sx = 0; sx < samples; ++sx) {
                    const float px = x + (sx + 0.5f) / samples;
                    const float py = y + (sy + 0.5f) / samples;
                    const bool outer = KiddosUI::roundedRectContains(
                        px, py, 0, 0, 358, 320, 26);
                    const bool inner = KiddosUI::roundedRectContains(
                        px, py, 10, 10, 338, 300, 16);
                    if (outer && !inner) ++coverage;
                }
            }

            if (coverage) {
                const Uint8 alpha = static_cast<Uint8>(
                    (coverage * 255 + 8) / 16);
                row[x] = SDL_MapRGBA(surface->format, 255, 255, 255, alpha);
            }
        }
    }

    if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    if (!texture) {
        std::fprintf(stderr, "KiddOS: Selection texture failed: %s\n",
                     SDL_GetError());
        return nullptr;
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
    return texture;
}

static bool loadControllerIcons(UI& ui) {
    const std::string movePath =
        KiddosServices::RuntimePaths::uiAsset("arrows-move.png");
    const std::string selectPath =
        KiddosServices::RuntimePaths::uiAsset("circle-letter-a.png");

    ui.controllerMoveIcon = IMG_LoadTexture(ui.renderer, movePath.c_str());
    if (!ui.controllerMoveIcon) {
        std::fprintf(stderr, "KiddOS: Could not load MOVE icon: %s\\n",
                     IMG_GetError());
        return false;
    }

    ui.controllerSelectIcon = IMG_LoadTexture(ui.renderer, selectPath.c_str());
    if (!ui.controllerSelectIcon) {
        std::fprintf(stderr, "KiddOS: Could not load SELECT icon: %s\\n",
                     IMG_GetError());
        return false;
    }

    std::fprintf(stderr, "KiddOS: Tabler controller icons loaded\\n");
    return true;
}

static bool loadHomeIcons(UI& ui) {
    const std::array<std::string, 4> paths = {
        KiddosServices::RuntimePaths::uiAsset("games.png"),
        KiddosServices::RuntimePaths::uiAsset("movies.png"),
        KiddosServices::RuntimePaths::uiAsset("music.png"),
        KiddosServices::RuntimePaths::uiAsset("tv-shows.png")
    };

    for (int i = 0; i < 4; ++i) {
        ui.homeIcons[i] = IMG_LoadTexture(ui.renderer, paths[i].c_str());
        if (!ui.homeIcons[i]) {
            std::fprintf(stderr, "KiddOS: Home icon %s failed to load: %s\n",
                         paths[i].c_str(), IMG_GetError());
            return false;
        }
        SDL_SetTextureColorMod(ui.homeIcons[i], 255, 255, 255);
    }
    std::fprintf(stderr, "KiddOS: All four CC0 home icons loaded\n");
    return true;
}

static void loadPlatformIcons(UI& ui) {
    const std::string path =
        KiddosServices::RuntimePaths::uiAsset("platform-icons.png");
    ui.platformIcons = IMG_LoadTexture(ui.renderer, path.c_str());
    int width = 0;
    int height = 0;
    if (!ui.platformIcons ||
        SDL_QueryTexture(ui.platformIcons, nullptr, nullptr,
                         &width, &height) != 0 ||
        width != 240 || height != 96) {
        std::fprintf(stderr,
            "KiddOS: platform icon sheet unavailable or invalid: %s\n",
            ui.platformIcons ? SDL_GetError() : IMG_GetError());
        if (ui.platformIcons) SDL_DestroyTexture(ui.platformIcons);
        ui.platformIcons = nullptr;
        return;
    }
    SDL_SetTextureBlendMode(ui.platformIcons, SDL_BLENDMODE_BLEND);
}

Text makeText(SDL_Renderer* r, TTF_Font* f, const char* value, SDL_Color color) {
    Text t;
    if (!value || !*value) return t;
    SDL_Surface* s = TTF_RenderUTF8_Blended(f, value, color);
    if (!s) {
        std::fprintf(stderr, "KiddOS: text render failed: %s\n", TTF_GetError());
        return t;
    }
    t.w = s->w;
    t.h = s->h;
    t.texture = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    return t;
}

void drawText(SDL_Renderer* r, const Text& t, int cx, int y) {
    if (!t.texture) return;
    SDL_Rect dst = {cx - t.w / 2, y, t.w, t.h};
    SDL_RenderCopy(r, t.texture, nullptr, &dst);
}

void drawTextAt(SDL_Renderer* r, TTF_Font* font,
                         const std::string& value, int x, int y,
                         SDL_Color color) {
    SDL_Surface* surface =
        TTF_RenderUTF8_Blended(font, value.c_str(), color);
    if (!surface) return;

    SDL_Texture* texture = SDL_CreateTextureFromSurface(r, surface);
    if (texture) {
        SDL_Rect destination = {x, y, surface->w, surface->h};
        SDL_RenderCopy(r, texture, nullptr, &destination);
        SDL_DestroyTexture(texture);
    }
    SDL_FreeSurface(surface);
}

void destroyText(Text& t);
void updateWifiStatus(UI& ui) {
    ui.wifi.powerKnown = ui.wifi.session.actualPowerKnown;
    ui.wifi.powered = ui.wifi.session.actualEnabled;
    ui.wifi.ipAddress = ui.wifi.session.ipv4;
    ui.wifi.status = ui.wifi.session.connection ==
            KiddosServices::WifiConnectionPhase::Connected
        ? WifiStatus::Connected
        : ui.wifi.session.actualEnabled
            ? WifiStatus::Disconnected : WifiStatus::Unknown;
}

bool loadWifiNetworks(UI& ui, bool scan) {
    if (ui.wifi.networkTask.pid > 0) return false;
    if (scan && !ui.wifi.powered) {
        ui.wifi.networkScanRetryAvailable = false;
        ui.wifi.listMessage = "TURN WI-FI ON TO SCAN";
        refreshWifiMenuText(ui);
        return false;
    }
    const auto kind = scan ? KiddosServices::WifiTaskKind::Scan
                           : KiddosServices::WifiTaskKind::List;
    if (!KiddosServices::startWifiNetworkTask(
            ui.wifi.networkTask,
            KiddosServices::RuntimePaths::kSystemWifiHelper, kind)) {
        ui.wifi.networkScanRetryAvailable = scan;
        ui.wifi.listMessage = "COULD NOT START NETWORK SCAN";
        ui.wifi.session.scanFinished(false, false);
        KiddosServices::recordWifiDiagnostic(
            std::string("network-task start failed kind=") +
            (scan ? "scan" : "list") +
            (scan ? " retry=available" : " retry=scan-action"));
        refreshWifiMenuText(ui);
        return false;
    }
    ui.wifi.networkTaskKind = kind;
    ui.wifi.networkScanRetryAvailable = false;
    KiddosServices::recordWifiDiagnostic(
        std::string("network-task start kind=") +
        (scan ? "scan" : "list"));
    if (scan) {
        ui.wifi.session.scanStarted();
        ui.wifi.scanAttempted = true;
        ui.wifi.listMessage = "SCANNING FOR NETWORKS...";
    } else {
        ui.wifi.listMessage = "UPDATING NETWORKS...";
    }
    refreshWifiMenuText(ui);
    return true;
}

void startWifiConnection(UI& ui, const WifiNetwork& network,
                         const std::string& password,
                         KiddosServices::WifiConnectionSource source) {
    ui.wifi.needsPassword = false;
    if (ui.wifi.connection.pid > 0) {
        const bool currentIsAutomatic =
            ui.wifi.session.source ==
                KiddosServices::WifiConnectionSource::SavedAutomatic ||
            ui.wifi.session.source ==
                KiddosServices::WifiConnectionSource::AutoReconnect;
        if ((source == KiddosServices::WifiConnectionSource::Manual ||
             source == KiddosServices::WifiConnectionSource::ManualRetry) &&
            currentIsAutomatic) {
            ui.wifi.pendingManualConnect = true;
            ui.wifi.pendingManualNetwork = network;
            ui.wifi.pendingManualPassword = password;
            KiddosServices::cancelWifiConnection(ui.wifi.connection);
            ui.wifi.listMessage = "CANCELLING AUTOMATIC CONNECTION...";
            refreshWifiMenuText(ui);
        }
        return;
    }
    if (!ui.wifi.session.beginConnection(network.name, network.path, source,
                                         network.saved,
                                         network.autoConnect)) return;

    if (!KiddosServices::startWifiConnection(
            ui.wifi.connection,
            KiddosServices::RuntimePaths::kSystemWifiHelper,
            network, password)) {
        ui.wifi.listMessage = "COULD NOT START CONNECTION";
        ui.wifi.session.connectionFailed(
            KiddosServices::WifiFailureReason::Generic,
            KiddosServices::WifiSessionModel::Clock::now());
        KiddosServices::recordWifiDiagnostic(
            "connection start failed retry=manual-action-available");
        return;
    }
    ui.wifi.listMessage = ui.wifi.session.detail(
        KiddosServices::WifiSessionModel::Clock::now());
    refreshWifiMenuText(ui);
}

void refreshWifiMenuText(UI& ui);

void pollWifiConnection(UI& ui) {
    const KiddosServices::WifiConnectionResult result =
        KiddosServices::pollWifiConnection(ui.wifi.connection);

    if (result == KiddosServices::WifiConnectionResult::Running) {
        const auto previous = ui.wifi.session.connection;
        if (ui.wifi.connection.progress == "authenticating")
            ui.wifi.session.connectionProgress(
                KiddosServices::WifiConnectionPhase::Authenticating);
        else if (ui.wifi.connection.progress == "obtaining-ip")
            ui.wifi.session.connectionProgress(
                KiddosServices::WifiConnectionPhase::ObtainingAddress);
        else
            ui.wifi.session.connectionProgress(
                KiddosServices::WifiConnectionPhase::Connecting);
        if (previous != ui.wifi.session.connection)
            refreshWifiMenuText(ui);
        return;
    }
    if (result == KiddosServices::WifiConnectionResult::Idle)
        return;

    if (result == KiddosServices::WifiConnectionResult::NeedsPassword) {
        ui.wifi.needsPassword = true;
        ui.wifi.session.connectionNeedsPassword();
        ui.wifi.listMessage = "PASSWORD REQUIRED - SELECT NETWORK";
        return;
    }
    using Result = KiddosServices::WifiConnectionResult;
    using Reason = KiddosServices::WifiFailureReason;
    if (result == Result::Connected) {
        ui.wifi.session.connectionSucceeded(ui.wifi.session.ipv4);
        ui.wifi.listMessage = ui.wifi.session.detail(
            KiddosServices::WifiSessionModel::Clock::now());
        (void)loadWifiNetworks(ui, false);
    } else if (result == Result::Cancelled) {
        ui.wifi.session.connectionCancelled();
        if (ui.wifi.pendingManualConnect) {
            const WifiNetwork pendingNetwork = ui.wifi.pendingManualNetwork;
            std::string pendingPassword =
                std::move(ui.wifi.pendingManualPassword);
            ui.wifi.pendingManualConnect = false;
            ui.wifi.pendingManualNetwork = {};
            ui.wifi.pendingManualPassword.clear();
            startWifiConnection(ui, pendingNetwork, pendingPassword,
                KiddosServices::WifiConnectionSource::Manual);
            std::fill(pendingPassword.begin(), pendingPassword.end(), '\0');
            return;
        }
        ui.wifi.listMessage = "CONNECTION CANCELLED";
    } else {
        const Reason reason = result == Result::IncorrectPassword
            ? Reason::IncorrectPassword : result == Result::TimedOut
                ? Reason::TimedOut : Reason::Generic;
        ui.wifi.session.connectionFailed(
            reason, KiddosServices::WifiSessionModel::Clock::now());
        ui.wifi.listMessage = ui.wifi.session.detail(
            KiddosServices::WifiSessionModel::Clock::now());
        KiddosServices::recordWifiDiagnostic(
            std::string("connection finished result=") +
            (result == Result::IncorrectPassword ? "incorrect-password" :
             result == Result::TimedOut ? "timeout" : "failed") +
            " retry=manual-network-action-available");
    }
    refreshWifiMenuText(ui);
}

void cancelWifiConnection(UI& ui) {
    KiddosServices::cancelWifiConnection(ui.wifi.connection);
}

void moveWifiSelection(UI& ui, int direction) {
    const int itemCount = 2 + static_cast<int>(ui.wifi.networks.size());
    ui.wifi.selectedRow += direction;

    if (ui.wifi.selectedRow < 0)
        ui.wifi.selectedRow = 0;
    if (ui.wifi.selectedRow >= itemCount)
        ui.wifi.selectedRow = itemCount - 1;

    constexpr int visibleRows = 4;
    if (ui.wifi.selectedRow < ui.wifi.scrollOffset)
        ui.wifi.scrollOffset = ui.wifi.selectedRow;
    if (ui.wifi.selectedRow >= ui.wifi.scrollOffset + visibleRows)
        ui.wifi.scrollOffset = ui.wifi.selectedRow - visibleRows + 1;
}

void refreshWifiMenuText(UI& ui) {
    const SDL_Color white = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;
    const SDL_Color green = ui.palette.success;
    const SDL_Color red = ui.palette.error;

    destroyText(ui.wifiPowerLabel);
    destroyText(ui.wifiConnectionLabel);
    destroyText(ui.wifiActionLabel);

    const std::string power = "WI-FI POWER: " +
        ui.wifi.session.compact(KiddosServices::WifiSessionModel::Clock::now());
    std::string connection = ui.wifi.session.detail(
        KiddosServices::WifiSessionModel::Clock::now());
    const bool changing = ui.wifi.pendingPowerRequest ||
        ui.wifi.powerChange.pid > 0 || ui.wifi.powerVerificationPending;
    const char* action = changing ? "WI-FI CHANGE IN PROGRESS..." :
        ui.wifi.session.services == KiddosServices::WifiPagePhase::Initializing
            ? "A  ENABLE WI-FI WHEN READY" :
        ui.wifi.session.services == KiddosServices::WifiPagePhase::Failed
            ? "A  RETRY NETWORK STARTUP" :
        ui.wifi.commandError ? "WI-FI CHANGE FAILED - A TO RETRY" :
        ui.wifi.session.services == KiddosServices::WifiPagePhase::Ready &&
                !ui.wifi.session.actualPowerKnown
            ? "A  RETRY NETWORK STARTUP" :
        !ui.wifi.session.actualPowerKnown ? "A  START WI-FI SERVICES" :
        ui.wifi.session.actualEnabled ? "A  TURN WI-FI OFF" : "A  TURN WI-FI ON";

    ui.wifiPowerLabel = makeText(ui.renderer, ui.labelFont, power.c_str(),
        ui.wifi.session.actualPowerKnown &&
                ui.wifi.session.actualEnabled ? green : muted);
    ui.wifiConnectionLabel = makeText(ui.renderer, ui.labelFont,
        connection.c_str(),
        ui.wifi.session.connection ==
                KiddosServices::WifiConnectionPhase::Connected ? green : muted);
    ui.wifiActionLabel = makeText(ui.renderer, ui.labelFont, action,
        ui.wifi.commandError ? red : white);
}

void refreshWifiSettings(UI& ui) {
    refreshWifiMenuText(ui);
}

namespace {

void failWifiStartup(UI& ui, const char* message) {
    KiddosServices::recordWifiDiagnostic(
        std::string("ui service-start failed message=") + message);
    ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Failed;
    ui.wifi.session.servicesFailed();
    ui.wifi.commandError = true;
    ui.wifi.serviceStatusDeadline = 0;
    ui.wifi.listMessage = message;
    refreshWifiMenuText(ui);
}

void failWifiPowerRequest(UI& ui, const char* message) {
    const bool requestedPower = ui.wifi.pendingPowerEnabled;
    const bool actualKnown = ui.wifi.session.actualPowerKnown;
    const bool actualPower = ui.wifi.session.actualEnabled;
    KiddosServices::recordWifiDiagnostic(
        std::string("ui radio-request failed requested=") +
        (requestedPower ? "on" : "off") + " actual-known=" +
        (actualKnown ? "1" : "0") + " actual=" +
        (actualPower ? "on" : "off") + " reason=" + message);
    ui.wifi.pendingPowerRequest = false;
    ui.wifi.powerCommandIssued = false;
    ui.wifi.powerVerificationPending = false;
    ui.wifi.commandError = true;
    ui.wifi.session.radioRequestFailedNow();
    updateWifiStatus(ui);
    if (!actualKnown) {
        ui.wifi.listMessage = "WI-FI RADIO STATE UNKNOWN - PRESS A TO RETRY";
    } else if (requestedPower) {
        ui.wifi.listMessage = actualPower
            ? "WI-FI IS ON - ENABLE REQUEST FAILED - PRESS A TO RETRY"
            : "WI-FI IS OFF - ENABLE FAILED - PRESS A TO RETRY";
    } else {
        ui.wifi.listMessage = actualPower
            ? "WI-FI IS ON - DISABLE FAILED - PRESS A TO RETRY"
            : "WI-FI IS OFF - DISABLE REQUEST FAILED - PRESS A TO RETRY";
    }
    refreshWifiMenuText(ui);
}

void beginWifiStartup(UI& ui) {
    KiddosServices::recordWifiDiagnostic("ui service-start callback begin");
    ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Initializing;
    ui.wifi.session.beginServices(ui.wifi.pendingPowerRequest &&
                                  ui.wifi.pendingPowerEnabled);
    ui.wifi.powerKnown = false;
    ui.wifi.commandError = false;
    ui.wifi.serviceStatusDeadline = 0;
    ui.wifi.listMessage = "STARTING NETWORK SERVICES...";
    if (!KiddosServices::startWifiServicesAsync(ui.wifi.serviceStartup))
        failWifiStartup(ui, "NETWORK START FAILED - PRESS A TO RETRY");
    refreshWifiMenuText(ui);
}

void finishWifiPowerRequest(UI& ui, bool discoverAfterEnable = true) {
    const bool requestedPower = ui.wifi.pendingPowerEnabled;
    KiddosServices::recordWifiDiagnostic(std::string("ui radio-request confirmed power=") +
        (requestedPower ? "on" : "off"));
    WifiPowerPreferenceStore preference;
    if (!preference.save(requestedPower)) {
        KiddosServices::recordWifiDiagnostic("ui radio-request preference-save failed");
        ui.wifi.pendingPowerRequest = false;
        ui.wifi.powerCommandIssued = false;
        ui.wifi.powerVerificationPending = false;
        ui.wifi.commandError = true;
        ui.wifi.listMessage = "WI-FI PREFERENCE SAVE FAILED";
        refreshWifiMenuText(ui);
        return;
    }

    ui.wifi.pendingPowerRequest = false;
    ui.wifi.powerCommandIssued = false;
    ui.wifi.powerVerificationPending = false;
    ui.wifi.commandError = false;
    ui.wifi.listMessage = requestedPower ? "WI-FI ENABLED" : "WI-FI DISABLED";
    ui.status.lastPoll = 0;
    ui.wifi.session.requestPower(requestedPower);
    if (!requestedPower) {
        ui.wifi.scanAttempted = false;
        std::fill(ui.wifi.pendingManualPassword.begin(),
                  ui.wifi.pendingManualPassword.end(), '\0');
        ui.wifi.pendingManualPassword.clear();
        ui.wifi.pendingManualNetwork = {};
        ui.wifi.pendingManualConnect = false;
        KiddosServices::cancelWifiConnection(ui.wifi.connection);
        KiddosServices::cancelWifiNetworkTask(ui.wifi.networkTask);
        ui.wifi.networkTaskKind = KiddosServices::WifiTaskKind::None;
    } else if (ui.wifi.powered && discoverAfterEnable) {
        (void)loadWifiNetworks(ui, true);
    }
    refreshWifiMenuText(ui);
}

bool finishWifiPowerFromObservation(UI& ui, const char* source,
                                    bool discoverAfterEnable = true) {
    if (!ui.wifi.pendingPowerRequest ||
        !ui.wifi.session.radioRequestSatisfied())
        return false;
    KiddosServices::recordWifiDiagnostic(
        std::string("radio-verification matched source=") + source);
    // ConnMan has already published the requested Powered value. Its CLI can
    // lag that notification while waiting for disconnect cleanup; stop waiting
    // on the wrapper and make the UI reflect the observed radio immediately.
    KiddosServices::cancelWifiOperation(ui.wifi.powerChange);
    ui.wifi.powerCommandIssued = false;
    finishWifiPowerRequest(ui, discoverAfterEnable);
    return true;
}

void refreshWifiMonitorSnapshot(UI& ui) {
    KiddosServices::WifiMonitor replacement;
    if (!KiddosServices::startWifiMonitor(
            replacement, KiddosServices::RuntimePaths::kSystemWifiHelper)) {
        KiddosServices::recordWifiDiagnostic(
            "radio-verification snapshot-start-failed");
        return;
    }
    KiddosServices::cancelWifiMonitor(ui.wifi.monitor);
    ui.wifi.monitor = std::move(replacement);
    ui.wifi.monitorStarted = true;
    KiddosServices::recordWifiDiagnostic(
        "radio-verification requested-fresh-connman-snapshot");
}

void beginWifiPowerRequest(UI& ui, bool discoverAfterEnable = true) {
    if (!ui.wifi.pendingPowerRequest || ui.wifi.powerCommandIssued ||
        ui.wifi.powerVerificationPending || !ui.wifi.monitor.ready)
        return;
    if (ui.wifi.powerKnown &&
        ui.wifi.powered == ui.wifi.pendingPowerEnabled) {
        KiddosServices::recordWifiDiagnostic("ui radio-request already-at-requested-state");
        finishWifiPowerRequest(ui, discoverAfterEnable);
        return;
    }
    if (!KiddosServices::setWifiPowerAsync(
            ui.wifi.pendingPowerEnabled, ui.wifi.powerChange)) {
        failWifiPowerRequest(ui, "WI-FI REQUEST FAILED - PRESS A TO RETRY");
        return;
    }
    ui.wifi.powerCommandIssued = true;
    KiddosServices::recordWifiDiagnostic(std::string("ui radio-command dispatched power=") +
        (ui.wifi.pendingPowerEnabled ? "on" : "off"));
    ui.wifi.commandError = false;
    ui.wifi.listMessage = ui.wifi.pendingPowerEnabled
        ? "ENABLING WI-FI..." : "DISABLING WI-FI...";
    refreshWifiMenuText(ui);
}

} // namespace

void openWifiSettings(UI& ui) {
    ui.wifi.deferNetworkDiscoveryUntilSettings = false;
    ui.wifi.mediaReturnObserveOnly = false;
    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready) {
        refreshWifiSettings(ui);
        if (!ui.wifi.monitorStarted) {
            ui.wifi.monitorStarted = KiddosServices::startWifiMonitor(
                ui.wifi.monitor,
                KiddosServices::RuntimePaths::kSystemWifiHelper);
            if (!ui.wifi.monitorStarted)
                ui.wifi.listMessage = "WI-FI STATUS MONITOR UNAVAILABLE";
        }
        if (ui.wifi.networks.empty() && ui.wifi.networkTask.pid <= 0)
            (void)loadWifiNetworks(ui, ui.wifi.powered);
        refreshWifiMenuText(ui);
        return;
    }
    if (ui.wifi.pagePhase != KiddosServices::WifiPagePhase::Initializing)
        beginWifiStartup(ui);
    else
        refreshWifiMenuText(ui);
}

void pollWifiServices(UI& ui) {
    const auto now = SDL_GetTicks();
    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Initializing) {
        if (ui.wifi.serviceStartup.pid > 0) {
            const auto result = KiddosServices::pollWifiOperation(
                ui.wifi.serviceStartup);
            if (result == KiddosServices::WifiOperationResult::Running)
                return;
            if (result != KiddosServices::WifiOperationResult::Succeeded) {
                failWifiStartup(ui, result ==
                    KiddosServices::WifiOperationResult::TimedOut
                        ? "NETWORK START TIMED OUT - PRESS A TO RETRY"
                        : "NETWORK START FAILED - PRESS A TO RETRY");
                return;
            }
            KiddosServices::recordWifiDiagnostic("ui service-start transaction succeeded");
            ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Ready;
            ui.wifi.serviceStatusDeadline = 0;
            ui.wifi.monitorStarted = KiddosServices::startWifiMonitor(
                ui.wifi.monitor,
                KiddosServices::RuntimePaths::kSystemWifiHelper);
            if (!ui.wifi.monitorStarted) {
                failWifiStartup(ui, "WI-FI STATUS UNAVAILABLE - PRESS A TO RETRY");
                return;
            }
            refreshWifiMenuText(ui);
        }
    }

    if (ui.wifi.monitor.pid > 0) {
        KiddosServices::WifiObservation observation;
        const auto result = KiddosServices::pollWifiMonitor(
            ui.wifi.monitor, observation);
        if (result == KiddosServices::WifiMonitorResult::Ready) {
            const bool mediaReturn = ui.wifi.mediaReturnObserveOnly;
            ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Ready;
            ui.wifi.session.servicesReady();
            const bool previousPowerKnown = ui.wifi.session.actualPowerKnown;
            const bool previousPower = ui.wifi.session.actualEnabled;
            ui.wifi.session.observeRadio(observation.powerKnown,
                                         observation.powered);
            if (observation.powerKnown &&
                (!previousPowerKnown || previousPower != observation.powered))
                KiddosServices::recordWifiDiagnostic(
                    std::string("radio-observation source=monitor-ready powered=") +
                    (observation.powered ? "on" : "off"));
            if (mediaReturn) {
                KiddosServices::recordWifiDiagnostic(
                    std::string("media-return live-state power=") +
                    (!observation.powerKnown ? "unknown" :
                        observation.powered ? "on" : "off") +
                    " connman=" +
                    (observation.connectionState.empty()
                        ? "unknown" : observation.connectionState) +
                    " supplicant=" +
                    (observation.supplicantState.empty()
                        ? "unknown" : observation.supplicantState) +
                    " action=observe-only");
                if (observation.powerKnown &&
                    !ui.wifi.pendingPowerRequest) {
                    if (observation.powered !=
                        ui.wifi.mediaReturnTargetEnabled)
                        KiddosServices::recordWifiDiagnostic(
                            std::string("media-return observed-radio-drift target=") +
                            (ui.wifi.mediaReturnTargetEnabled ? "on" : "off") +
                            " actual=" +
                            (observation.powered ? "on" : "off") +
                            " action=observe-only");
                    // The monitor is authoritative after full-screen media.
                    // A stale snapshot must never issue connmanctl enable or
                    // disable and turn a transient device loss into a radio
                    // power cycle.
                    ui.wifi.session.requestPower(observation.powered);
                }
            } else if (!ui.wifi.pendingPowerRequest) {
                ui.wifi.session.requestPower(observation.powered);
            }
            const bool observationActive =
                KiddosServices::wifiObservationHasActiveConnection(
                    observation.connectionState.c_str(),
                    observation.supplicantState.c_str());
            if (!observation.servicePath.empty() &&
                (observationActive ||
                 ui.wifi.session.servicePath == observation.servicePath) &&
                (ui.wifi.session.source == KiddosServices::WifiConnectionSource::None ||
                 ui.wifi.session.servicePath == observation.servicePath)) {
                ui.wifi.session.servicePath = observation.servicePath;
                ui.wifi.session.networkName = observation.networkName;
                ui.wifi.session.savedNetwork = observation.saved;
                ui.wifi.session.autoConnect = observation.autoConnect;
            }
            if (observationActive &&
                ui.wifi.session.source == KiddosServices::WifiConnectionSource::None &&
                ui.wifi.session.savedNetwork && ui.wifi.session.autoConnect &&
                ui.wifi.session.requestedEnabled)
                ui.wifi.session.source =
                    KiddosServices::WifiConnectionSource::SavedAutomatic;
            ui.wifi.session.observeConnection(observation.connectionState,
                observation.supplicantState, observation.ipv4,
                KiddosServices::WifiSessionModel::Clock::now());
            ui.wifi.monitorStarted = true;
            updateWifiStatus(ui);
            if ((ui.wifi.powerCommandIssued ||
                 ui.wifi.powerVerificationPending) &&
                finishWifiPowerFromObservation(ui, "monitor-ready",
                    !ui.wifi.deferNetworkDiscoveryUntilSettings))
                return;
            if (ui.wifi.networks.empty() &&
                !ui.wifi.deferNetworkDiscoveryUntilSettings)
                (void)loadWifiNetworks(ui, ui.wifi.powered);
            ui.wifi.mediaReturnObserveOnly = false;
            beginWifiPowerRequest(ui,
                !ui.wifi.deferNetworkDiscoveryUntilSettings);
            refreshWifiMenuText(ui);
        } else if (result == KiddosServices::WifiMonitorResult::Updated) {
            const auto previous = ui.wifi.session.connection;
            const bool previousPowerKnown = ui.wifi.session.actualPowerKnown;
            const bool previousPower = ui.wifi.session.actualEnabled;
            ui.wifi.session.observeRadio(observation.powerKnown,
                                         observation.powered);
            if (observation.powerKnown &&
                (!previousPowerKnown || previousPower != observation.powered))
                KiddosServices::recordWifiDiagnostic(
                    std::string("radio-observation source=monitor-change powered=") +
                    (observation.powered ? "on" : "off"));
            if (!ui.wifi.pendingPowerRequest)
                ui.wifi.session.requestPower(observation.powered);
            const bool observationActive =
                KiddosServices::wifiObservationHasActiveConnection(
                    observation.connectionState.c_str(),
                    observation.supplicantState.c_str());
            if (!observation.servicePath.empty() &&
                (observationActive ||
                 ui.wifi.session.servicePath == observation.servicePath) &&
                (ui.wifi.session.source == KiddosServices::WifiConnectionSource::None ||
                 ui.wifi.session.servicePath == observation.servicePath)) {
                ui.wifi.session.servicePath = observation.servicePath;
                ui.wifi.session.networkName = observation.networkName;
                ui.wifi.session.savedNetwork = observation.saved;
                ui.wifi.session.autoConnect = observation.autoConnect;
            }
            if (observationActive &&
                ui.wifi.session.source == KiddosServices::WifiConnectionSource::None &&
                ui.wifi.session.savedNetwork && ui.wifi.session.autoConnect &&
                ui.wifi.session.requestedEnabled)
                ui.wifi.session.source =
                    KiddosServices::WifiConnectionSource::SavedAutomatic;
            ui.wifi.session.observeConnection(observation.connectionState,
                observation.supplicantState, observation.ipv4,
                KiddosServices::WifiSessionModel::Clock::now());
            if (previous == KiddosServices::WifiConnectionPhase::Connected &&
                ui.wifi.session.connection ==
                    KiddosServices::WifiConnectionPhase::Lost)
                ui.wifi.listMessage = "CONNECTION LOST";
            updateWifiStatus(ui);
            if ((ui.wifi.powerCommandIssued ||
                 ui.wifi.powerVerificationPending) &&
                finishWifiPowerFromObservation(ui, "monitor-change"))
                return;
            if (ui.wifi.networks.empty() &&
                     !ui.wifi.deferNetworkDiscoveryUntilSettings &&
                     ui.wifi.networkTask.pid <= 0)
                (void)loadWifiNetworks(ui, ui.wifi.powered);
            refreshWifiMenuText(ui);
        } else if (result == KiddosServices::WifiMonitorResult::Failed ||
                   result == KiddosServices::WifiMonitorResult::Exited) {
            KiddosServices::cancelWifiMonitor(ui.wifi.monitor);
            ui.wifi.monitorStarted = false;
            ui.wifi.commandError = true;
            ui.wifi.session.servicesFailed();
            if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Initializing)
                failWifiStartup(ui, "WI-FI STATUS UNAVAILABLE - PRESS A TO RETRY");
            else
                ui.wifi.listMessage = "WI-FI STATUS LOST - PRESS A TO RETRY";
        }
    }

    if (ui.wifi.networkTask.pid > 0) {
        std::vector<WifiNetwork> updatedNetworks;
        const auto result = KiddosServices::pollWifiNetworkTask(
            ui.wifi.networkTask, updatedNetworks);
        if (result != KiddosServices::WifiTaskResult::Running &&
            result != KiddosServices::WifiTaskResult::Idle) {
            const auto completedKind = ui.wifi.networkTaskKind;
            ui.wifi.networkTaskKind = KiddosServices::WifiTaskKind::None;
            if (result == KiddosServices::WifiTaskResult::Succeeded) {
                if (completedKind == KiddosServices::WifiTaskKind::Forget ||
                    completedKind == KiddosServices::WifiTaskKind::Disconnect) {
                    ui.wifi.listMessage = completedKind ==
                            KiddosServices::WifiTaskKind::Forget
                        ? "SAVED NETWORK FORGOTTEN" : "DISCONNECTED";
                    (void)loadWifiNetworks(ui, false);
                    refreshWifiMenuText(ui);
                    return;
                }
                std::string selectedPath;
                const int selectedIndex = ui.wifi.selectedRow - 2;
                if (selectedIndex >= 0 && selectedIndex <
                    static_cast<int>(ui.wifi.networks.size()))
                    selectedPath = ui.wifi.networks[
                        static_cast<std::size_t>(selectedIndex)].path;
                ui.wifi.networks = std::move(updatedNetworks);
                ui.wifi.networkScanRetryAvailable =
                    completedKind == KiddosServices::WifiTaskKind::Scan &&
                    ui.wifi.networks.empty();
                if (!selectedPath.empty()) {
                    for (std::size_t index = 0;
                         index < ui.wifi.networks.size(); ++index) {
                        if (ui.wifi.networks[index].path == selectedPath) {
                            ui.wifi.selectedRow = static_cast<int>(index) + 2;
                            break;
                        }
                    }
                }
                if (completedKind == KiddosServices::WifiTaskKind::Scan) {
                    ui.wifi.session.scanFinished(true,
                                                 !ui.wifi.networks.empty());
                    ui.wifi.listMessage = ui.wifi.networks.empty()
                        ? "NO NETWORKS FOUND - SCAN AGAIN" : "SELECT A NETWORK";
                    if (ui.wifi.session.requestedEnabled &&
                        ui.wifi.session.connection ==
                            KiddosServices::WifiConnectionPhase::Idle) {
                        const auto saved = std::find_if(
                            ui.wifi.networks.begin(), ui.wifi.networks.end(),
                            [](const WifiNetwork& network) {
                                return network.saved && network.autoConnect;
                            });
                        if (saved != ui.wifi.networks.end())
                            startWifiConnection(ui, *saved, "",
                                KiddosServices::WifiConnectionSource::SavedAutomatic);
                    }
                } else if (completedKind == KiddosServices::WifiTaskKind::List &&
                           ui.wifi.session.requestedEnabled &&
                           ui.wifi.powered && !ui.wifi.scanAttempted) {
                    (void)loadWifiNetworks(ui, true);
                }
            } else {
                ui.wifi.session.scanFinished(false, false);
                ui.wifi.networkScanRetryAvailable =
                    completedKind == KiddosServices::WifiTaskKind::Scan ||
                    completedKind == KiddosServices::WifiTaskKind::List;
                const char* kind = completedKind ==
                        KiddosServices::WifiTaskKind::Scan
                    ? "scan" : "list";
                const char* resultName =
                    result == KiddosServices::WifiTaskResult::TimedOut
                        ? "timeout" :
                    result == KiddosServices::WifiTaskResult::Cancelled
                        ? "cancelled" : "failed";
                KiddosServices::recordWifiDiagnostic(
                    std::string("network-task finished kind=") + kind +
                    " result=" + resultName + " retry=" +
                    (ui.wifi.networkScanRetryAvailable
                        ? "available" : "scan-action-available"));
                ui.wifi.listMessage = result ==
                        KiddosServices::WifiTaskResult::TimedOut
                    ? (completedKind == KiddosServices::WifiTaskKind::Scan
                        ? "SCAN TIMED OUT - PRESS A TO RETRY"
                        : "NETWORK REQUEST TIMED OUT - PRESS A TO RETRY")
                    : result == KiddosServices::WifiTaskResult::Cancelled
                        ? "REQUEST CANCELLED - PRESS A TO SCAN AGAIN"
                        : (completedKind == KiddosServices::WifiTaskKind::Scan
                            ? "SCAN FAILED - PRESS A TO RETRY"
                            : "NETWORK REQUEST FAILED - PRESS A TO SCAN AGAIN");
            }
            refreshWifiMenuText(ui);
        }
    }

    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready &&
        ui.wifi.powerChange.pid > 0) {
        const auto result = KiddosServices::pollWifiOperation(ui.wifi.powerChange);
        if (result == KiddosServices::WifiOperationResult::Running)
            return;
        if (result != KiddosServices::WifiOperationResult::Succeeded) {
            if (finishWifiPowerFromObservation(ui,
                    "command-exit-radio-already-matched"))
                return;
            failWifiPowerRequest(ui, result ==
                KiddosServices::WifiOperationResult::TimedOut
                    ? "WI-FI CHANGE TIMED OUT - PRESS A TO RETRY"
                    : "WI-FI CHANGE FAILED - PRESS A TO RETRY");
            return;
        }
        ui.wifi.powerCommandIssued = false;
        if (!ui.wifi.pendingPowerRequest) {
            updateWifiStatus(ui);
            refreshWifiMenuText(ui);
            return;
        }
        if (ui.wifi.session.radioRequestSatisfied()) {
            KiddosServices::recordWifiDiagnostic(
                "radio-verification matched source=pre-exit-observation");
            finishWifiPowerRequest(ui,
                !ui.wifi.deferNetworkDiscoveryUntilSettings);
            return;
        }
        ui.wifi.powerVerificationPending = true;
        ui.wifi.powerVerificationDeadline = now + 15000U;
        refreshWifiMonitorSnapshot(ui);
    }

    if (ui.wifi.powerVerificationPending &&
        SDL_TICKS_PASSED(now, ui.wifi.powerVerificationDeadline)) {
        failWifiPowerRequest(ui,
            "WI-FI RADIO DID NOT RESPOND - PRESS A TO RETRY");
    }

    if (!ui.wifi.deferNetworkDiscoveryUntilSettings &&
        ui.wifi.session.retryDue(
            KiddosServices::WifiSessionModel::Clock::now())) {
        const auto target = std::find_if(ui.wifi.networks.begin(),
            ui.wifi.networks.end(), [&](const WifiNetwork& network) {
                return network.path == ui.wifi.session.servicePath;
            });
        if (target != ui.wifi.networks.end())
            startWifiConnection(ui, *target, "",
                KiddosServices::WifiConnectionSource::AutoReconnect);
        else
            ui.wifi.session.connectionFailed(
                KiddosServices::WifiFailureReason::NetworkUnavailable,
                KiddosServices::WifiSessionModel::Clock::now());
    }

    beginWifiPowerRequest(ui);
}

void cancelWifiServices(UI& ui) {
    KiddosServices::cancelWifiOperation(ui.wifi.serviceStartup);
    KiddosServices::cancelWifiOperation(ui.wifi.powerChange);
    KiddosServices::cancelWifiNetworkTask(ui.wifi.networkTask);
    KiddosServices::cancelWifiConnection(ui.wifi.connection);
    const auto cleanupDeadline = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(350);
    while ((ui.wifi.connection.pid > 0 || ui.wifi.networkTask.pid > 0) &&
           std::chrono::steady_clock::now() < cleanupDeadline) {
        (void)KiddosServices::pollWifiConnection(ui.wifi.connection);
        (void)KiddosServices::pollWifiNetworkTask(
            ui.wifi.networkTask, ui.wifi.networks);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    KiddosServices::cancelWifiMonitor(ui.wifi.monitor);
    ui.wifi.monitorStarted = false;
    std::fill(ui.wifi.pendingManualPassword.begin(),
              ui.wifi.pendingManualPassword.end(), '\0');
    ui.wifi.pendingManualPassword.clear();
    ui.wifi.pendingManualNetwork = {};
    ui.wifi.pendingManualConnect = false;
}

void resumeWifiAfterMediaLaunch(
        UI& ui,
        const KiddosServices::WifiMediaLaunchHandoff& handoff) {
    using KiddosServices::WifiMediaResumeAction;
    const auto action = KiddosServices::wifiMediaResumeAction(handoff);
    KiddosServices::recordWifiDiagnostic(
        std::string("media-return radio-target=") +
        (handoff.requestedEnabled ? "on" : "off") +
        " prior-actual-known=" + (handoff.actualPowerKnown ? "1" : "0") +
        " prior-actual=" + (handoff.actualEnabled ? "on" : "off") +
        " action=" + (action == WifiMediaResumeAction::LeaveUninitialized
            ? "leave-uninitialized"
            : "observe-existing"));
    if (action == WifiMediaResumeAction::LeaveUninitialized) return;

    if (handoff.servicesWereReady) {
        ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Ready;
        ui.wifi.session.servicesReady();
    } else {
        ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Uninitialized;
        ui.wifi.session.services = KiddosServices::WifiPagePhase::Uninitialized;
    }
    // A radio command cancelled during UI teardown is not replayed against a
    // later ConnMan snapshot. Parent Center can issue a new explicit request.
    ui.wifi.pendingPowerRequest = false;
    ui.wifi.powerCommandIssued = false;
    ui.wifi.powerVerificationPending = false;
    ui.wifi.pendingPowerEnabled = handoff.requestedEnabled;
    ui.wifi.mediaReturnObserveOnly = true;
    ui.wifi.mediaReturnTargetEnabled = handoff.requestedEnabled;
    ui.wifi.deferNetworkDiscoveryUntilSettings = true;
    ui.wifi.monitorStarted = KiddosServices::startWifiMonitor(
        ui.wifi.monitor, KiddosServices::RuntimePaths::kSystemWifiHelper);
    if (!ui.wifi.monitorStarted) {
        KiddosServices::recordWifiDiagnostic(
            "media-return monitor-start-failed; no radio command or scan issued");
        ui.wifi.commandError = true;
        ui.wifi.listMessage = "WI-FI STATUS UNAVAILABLE - PRESS A TO RETRY";
    }
}

void toggleWifiPower(UI& ui) {
    if (ui.wifi.pendingPowerRequest || ui.wifi.powerChange.pid > 0 ||
        ui.wifi.powerVerificationPending) {
        ui.wifi.listMessage = "WI-FI CHANGE IN PROGRESS...";
        refreshWifiMenuText(ui);
        return;
    }
    const auto action = KiddosServices::wifiToggleAction(
        ui.wifi.session.services, ui.wifi.session.actualPowerKnown,
        ui.wifi.session.actualEnabled);
    const char* actionName =
        action == KiddosServices::WifiToggleAction::StartAndEnable
            ? "start-and-enable" :
        action == KiddosServices::WifiToggleAction::QueueEnable
            ? "queue-enable" :
        action == KiddosServices::WifiToggleAction::Enable
            ? "enable" : "disable";
    KiddosServices::recordWifiDiagnostic(
        std::string("ui toggle callback action=") + actionName +
        " phase=" + std::to_string(static_cast<int>(ui.wifi.session.services)) +
        " power-known=" + (ui.wifi.session.actualPowerKnown ? "1" : "0") +
        " powered=" + (ui.wifi.session.actualEnabled ? "1" : "0"));
    if (action == KiddosServices::WifiToggleAction::QueueEnable) {
        ui.wifi.pendingPowerRequest = true;
        ui.wifi.pendingPowerEnabled = true;
        ui.wifi.session.requestPower(true);
        ui.wifi.commandError = false;
        ui.wifi.listMessage = "WI-FI WILL ENABLE WHEN READY...";
        refreshWifiMenuText(ui);
        return;
    }
    if (action == KiddosServices::WifiToggleAction::StartAndEnable) {
        ui.wifi.pendingPowerRequest = true;
        ui.wifi.pendingPowerEnabled = true;
        if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready) {
            ui.wifi.session.requestPower(true);
            if (ui.wifi.monitor.pid <= 0) {
                ui.wifi.monitorStarted = KiddosServices::startWifiMonitor(
                    ui.wifi.monitor,
                    KiddosServices::RuntimePaths::kSystemWifiHelper);
            }
            if (!ui.wifi.monitorStarted) {
                failWifiStartup(ui, "WI-FI STATUS UNAVAILABLE - PRESS A TO RETRY");
                return;
            }
            if (ui.wifi.monitor.ready)
                beginWifiPowerRequest(ui);
        } else {
            beginWifiStartup(ui);
        }
        return;
    }

    ui.wifi.pendingPowerRequest = true;
    ui.wifi.pendingPowerEnabled =
        action == KiddosServices::WifiToggleAction::Enable;
    ui.wifi.session.requestPower(ui.wifi.pendingPowerEnabled);
    if (!ui.wifi.pendingPowerEnabled) {
        std::fill(ui.wifi.pendingManualPassword.begin(),
                  ui.wifi.pendingManualPassword.end(), '\0');
        ui.wifi.pendingManualPassword.clear();
        ui.wifi.pendingManualNetwork = {};
        ui.wifi.pendingManualConnect = false;
        ui.wifi.session.cancelRetry();
        KiddosServices::cancelWifiConnection(ui.wifi.connection);
        KiddosServices::cancelWifiNetworkTask(ui.wifi.networkTask);
        ui.wifi.networkTaskKind = KiddosServices::WifiTaskKind::None;
    }
    beginWifiPowerRequest(ui);
}

void updateBattery(UI& ui) {
    Uint32 now = SDL_GetTicks();
    if (ui.status.lastPoll != 0 && now - ui.status.lastPoll < 5000)
        return;
    ui.status.lastPoll = now;
    const KiddosServices::BatteryReading reading =
        KiddosServices::readBattery();
    if (reading.capacityValid)
        ui.status.batteryPercent = reading.percent;
    ui.status.externalPower = reading.externalPower;

}

void drawSimplePanel(UI& ui) {
    SDL_SetRenderDrawColor(ui.renderer, ui.palette.background.r,
        ui.palette.background.g, ui.palette.background.b, 255);
    SDL_RenderClear(ui.renderer);
}

void beginArtworkPageTransition(UI& ui, int direction) {
    if (direction != -1 && direction != 1) return;
    ui.artworkTransitionDirection = direction;
    ui.artworkTransitionStarted = SDL_GetTicks();
}

int artworkPageOffset(const UI& ui) {
    return KiddosUI::artworkPageTransitionOffset(
        ui.artworkTransitionDirection, ui.artworkTransitionStarted,
        SDL_GetTicks());
}

void drawHardwareNotice(UI& ui) {
    if (ui.selectHoldOverlayActive)
        KiddosUI::drawSelectHoldOverlay(ui.renderer, ui.footerFont,
            ui.selectHoldOverlayPercent, ui.palette.panel,
            ui.palette.accent, ui.palette.text);

    if (ui.selectHoldOverlayActive) return;

    if (const auto* card = ui.systemControlOverlay.current(
            KiddosUI::SystemControlOverlay::Clock::now())) {
        const auto label = card->label();
        KiddosUI::drawSystemOverlayCard(ui.renderer, ui.footerFont,
            label.c_str(), card->fillPercent(), ui.palette.panel,
            ui.palette.accent, ui.palette.text);
        return;
    }

    if (ui.hardwareNotice.empty() ||
        SDL_TICKS_PASSED(SDL_GetTicks(), ui.hardwareNoticeUntil))
        return;

    SDL_Renderer* renderer = ui.renderer;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, ui.palette.panel.r,
        ui.palette.panel.g, ui.palette.panel.b, 232);
    SDL_Rect background{180, 622, 360, 52};
    SDL_RenderFillRect(renderer, &background);
    drawTextAt(renderer, ui.labelFont, ui.hardwareNotice, 202, 637,
               ui.palette.text);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

void applyUITheme(UI& ui, int themeIndex) {
    const int nextTheme = std::clamp(themeIndex, 0, 7);
    ui.themeIndex = nextTheme;
    ui.palette = kiddosThemePalette(ui.themeIndex);
    refreshSharedHeaderTheme(ui);
    if (ui.headingFont && ui.renderer) {
        auto replace = [&](Text& target, TTF_Font* font,
                           const char* value, SDL_Color color) {
            destroyText(target);
            target = makeText(ui.renderer, font, value, color);
        };
        const SDL_Color text = ui.palette.text;
        const SDL_Color muted = ui.palette.muted;
            replace(ui.subtitle, ui.footerFont, "CHOOSE A GAME", muted);
        replace(ui.movieSubtitle, ui.footerFont, "CHOOSE A MOVIE", muted);
        replace(ui.movieFooter, ui.footerFont,
            "D-PAD MOVE   A PLAY   B BACK   START MENU", muted);
        replace(ui.tvSubtitle, ui.footerFont, "CHOOSE A SHOW", muted);
        replace(ui.tvFooter, ui.footerFont,
            "D-PAD MOVE   A OPEN   B BACK   START MENU", muted);
        replace(ui.musicSubtitle, ui.footerFont, "CHOOSE A SONG", muted);
        replace(ui.musicFooter, ui.footerFont,
            "D-PAD MOVE   A PLAY   B BACK   START MENU", muted);
        replace(ui.musicNowPlayingSection, ui.footerFont, "NOW PLAYING", muted);
        replace(ui.musicTrackPlayingBadge, ui.footerFont,
                "NOW PLAYING", ui.palette.background);
        for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot) {
            replace(ui.musicTrackListNoArtwork[slot], ui.footerFont,
                    "NO ART", muted);
            ui.musicTrackListIndices[slot] = -1;
        }
        constexpr const char* musicGlyphs[] = {
            "X", "L", "A", "R", "START", "B"
        };
        for (int i = 0; i < 6; ++i)
            replace(ui.musicButtonGlyphs[i], ui.footerFont,
                    musicGlyphs[i], text);
        replace(ui.homeSubtitle, ui.footerFont,
            "CHOOSE SOMETHING TO PLAY", muted);
        replace(ui.homeLabels[0], ui.labelFont, "GAMES", text);
        replace(ui.homeLabels[1], ui.labelFont, "MOVIES", text);
        replace(ui.homeLabels[2], ui.labelFont, "MUSIC", text);
        replace(ui.homeLabels[3], ui.labelFont, "TV SHOWS", text);
        replace(ui.homeComingSoon[0], ui.footerFont, "", muted);
        replace(ui.homeComingSoon[1], ui.footerFont, "", muted);
        replace(ui.footer, ui.footerFont,
            "D-PAD  MOVE     A  SELECT     START  MENU", muted);
        replace(ui.selectedFooter, ui.footerFont,
            "D-PAD MOVE   A SELECT   B BACK   START MENU", muted);
        replace(ui.actionLabels[0], ui.labelFont, "PLAY", text);
        replace(ui.actionLabels[1], ui.labelFont, "GAME INFO", text);
        replace(ui.infoBody, ui.labelFont,
            "Choose Play to start this game.", muted);
        replace(ui.menuHeading, ui.headingFont, "SYSTEM MENU", text);
        replace(ui.menuItems[0], ui.parentLibraryFont, "Parent Mode", text);
        replace(ui.menuItems[1], ui.parentLibraryFont, "Shut Down", text);
        replace(ui.menuFooter, ui.footerFont, "A  SELECT     B  BACK", muted);
        replace(ui.confirmHeading, ui.parentLibraryFont, "SHUT DOWN?", text);
        replace(ui.confirmBody, ui.parentLibraryFont,
            "Are you sure you want to turn off the system?", text);
        replace(ui.pinPrompt, ui.parentLibraryFont, "ENTER PARENT PIN", text);
        replace(ui.pinFooter, ui.footerFont,
            "D-PAD  EDIT     A  UNLOCK     B  BACK", muted);
        replace(ui.pinError, ui.parentLibraryFont,
            "INCORRECT PIN - TRY AGAIN", ui.palette.error);
        replace(ui.parentHeading, ui.headingFont, "PARENT CENTER", text);
        replace(ui.parentFooter, ui.footerFont,
            "UP/DOWN MOVE   A SELECT   B BACK", muted);
        replace(ui.wifiHeading, ui.headingFont, "WI-FI SETTINGS", text);
        replace(ui.wifiPowerLabel, ui.labelFont, "WI-FI POWER: UNKNOWN", muted);
        replace(ui.wifiConnectionLabel, ui.labelFont,
            "CONNECTION: UNKNOWN", muted);
        replace(ui.wifiActionLabel, ui.labelFont,
            "WI-FI POWER UNAVAILABLE", muted);
        replace(ui.wifiFooter, ui.footerFont,
            "UP/DOWN MOVE   A SELECT   B BACK", muted);

        if (ui.mediaBrowser) {
            refreshGameArtwork(ui);
            updateSelectedGameText(ui, ui.mediaBrowser->games.selectedRow);
            refreshMediaArtwork(ui);
            if (ui.mediaBrowser->musicPlaylistIndex >= 0)
                refreshMusicTrackArtwork(ui,
                    ui.mediaBrowser->musicPlaylistIndex,
                    ui.mediaBrowser->musicTracks.scrollOffset,
                    ui.mediaBrowser->musicTracks.selectedRow);
        }
        refreshWifiMenuText(ui);
        const auto& games = KiddosServices::games();
        for (int index = 0; index < 4; ++index) {
            if (ui.slotLabels[index].texture) {
                const bool available = index < static_cast<int>(games.size()) &&
                    games[static_cast<std::size_t>(index)].available;
                const char* value = available ? "NO ARTWORK" : "EMPTY SLOT";
                replace(ui.slotLabels[index], ui.footerFont, value, muted);
            }
        }
    }
    for (auto* texture : ui.homeIcons)
        if (texture) SDL_SetTextureColorMod(texture, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b);
    for (auto* texture : ui.parentMenuIcons)
        if (texture) SDL_SetTextureColorMod(texture, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b);
    if (ui.controllerMoveIcon)
        SDL_SetTextureColorMod(ui.controllerMoveIcon, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b);
    if (ui.controllerSelectIcon)
        SDL_SetTextureColorMod(ui.controllerSelectIcon, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b);
    if (ui.homeSelectionFrame)
        SDL_SetTextureColorMod(ui.homeSelectionFrame, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b);
}

void destroyText(Text& t) {
    if (t.texture) SDL_DestroyTexture(t.texture);
    t.texture = nullptr;
}

Text makeArtworkCaption(UI& ui, const std::string& source) {
    std::string text = source;
    const int maxWidth = 288;
    const auto widthOf = [&](const std::string& value) {
        int width = 0;
        TTF_SizeUTF8(ui.labelFont, value.c_str(), &width, nullptr);
        return width;
    };
    while (!text.empty() && widthOf(text + "...") > maxWidth) {
        std::size_t cut = text.size() - 1;
        while (cut > 0 &&
               (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80)
            --cut;
        text.resize(cut);
    }
    if (text != source) text += "...";
    return makeText(ui.renderer, ui.labelFont, text.c_str(), ui.palette.text);
}

bool loadMusicArtwork(UI& ui, const std::string& path) {
    if (ui.musicArtwork) {
        SDL_DestroyTexture(ui.musicArtwork);
        ui.musicArtwork = nullptr;
    }

    if (path.empty()) return false;
    ui.musicArtwork = IMG_LoadTexture(ui.renderer, path.c_str());
    if (!ui.musicArtwork) {
        std::fprintf(stderr, "KiddOS: music artwork unavailable (%s): %s\n",
                     path.c_str(), IMG_GetError());
        return false;
    }
    return true;
}

void closeUI(UI& ui) {
    destroyText(ui.headerClockText);
    destroyText(ui.headerClockPeriod);
    destroyText(ui.headerWifiStateText);
    destroyText(ui.headerBatteryPercentText);
    for (int index = 0; index < 2; ++index) {
        destroyText(ui.headerHintLabels[index]);
        destroyText(ui.headerHintSecondLines[index]);
        destroyText(ui.headerHintButtons[index]);
    }
    destroyText(ui.homeSubtitle);
    destroyText(ui.movieSubtitle);
    destroyText(ui.movieFooter);
    destroyText(ui.tvSubtitle);
    destroyText(ui.tvFooter);
    destroyText(ui.musicSubtitle);
    destroyText(ui.musicFooter);
    destroyText(ui.musicNowPlayingTitle);
    destroyText(ui.musicNowPlayingArtist);
    destroyText(ui.musicNowPlayingElapsed);
    destroyText(ui.musicNowPlayingDuration);
    destroyText(ui.musicNowPlayingCount);
    destroyText(ui.musicNowPlayingSection);
    destroyText(ui.musicTrackPlayingBadge);
    destroyText(ui.musicTrackSelectedBadge);
    for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot) {
        destroyText(ui.musicTrackListTitles[slot]);
        destroyText(ui.musicTrackListArtists[slot]);
        destroyText(ui.musicTrackListNoArtwork[slot]);
        if (ui.musicTrackListImages[slot])
            SDL_DestroyTexture(ui.musicTrackListImages[slot]);
    }
    for (int i = 0; i < 6; ++i) destroyText(ui.musicButtonGlyphs[i]);
    if (ui.musicArtwork) SDL_DestroyTexture(ui.musicArtwork);
    if (ui.homeBrandingBadge)
        SDL_DestroyTexture(ui.homeBrandingBadge);
    if (ui.homeBrandingBadgeSource)
        SDL_FreeSurface(ui.homeBrandingBadgeSource);
    if (ui.homeSelectionFrame) SDL_DestroyTexture(ui.homeSelectionFrame);
    if (ui.controllerMoveIcon)
        SDL_DestroyTexture(ui.controllerMoveIcon);
    if (ui.controllerSelectIcon)
        SDL_DestroyTexture(ui.controllerSelectIcon);
    for (int i = 0; i < 4; ++i) destroyText(ui.homeLabels[i]);
    for (int i = 0; i < 2; ++i) destroyText(ui.homeComingSoon[i]);
    destroyText(ui.subtitle);
    destroyText(ui.footer);
    destroyText(ui.selectedFooter);
    destroyText(ui.selectedTitle);
    destroyText(ui.selectedPlatform);
    destroyText(ui.infoBody);
    for (int i = 0; i < 2; ++i) destroyText(ui.actionLabels[i]);
    destroyText(ui.menuHeading);
    for (int i = 0; i < 2; ++i) destroyText(ui.menuItems[i]);
    destroyText(ui.menuFooter);
    destroyText(ui.confirmHeading);
    destroyText(ui.confirmBody);
    destroyText(ui.confirmFooter);
    destroyText(ui.pinPrompt);
    destroyText(ui.pinFooter);
    destroyText(ui.pinError);
    destroyText(ui.parentHeading);
    destroyText(ui.parentFooter);
    destroyText(ui.wifiHeading);
    destroyText(ui.wifiPowerLabel);
    destroyText(ui.wifiConnectionLabel);
    destroyText(ui.wifiActionLabel);
    destroyText(ui.wifiFooter);
    for (int i = 0; i < 5; ++i) {
        if (ui.parentLibraryImages[i])
            SDL_DestroyTexture(ui.parentLibraryImages[i]);
        ui.parentLibraryImages[i] = nullptr;
        ui.parentLibraryArtworkPaths[i].clear();
    }

    for (int i = 0; i < 4; ++i) {
        if (ui.parentSlotImages[i])
            SDL_DestroyTexture(ui.parentSlotImages[i]);
        ui.parentSlotImages[i] = nullptr;
        ui.parentSlotArtworkPaths[i].clear();
    }
    for (int i = 0; i < 9; ++i) {
        if (ui.parentMenuIcons[i]) SDL_DestroyTexture(ui.parentMenuIcons[i]);
    }
    if (ui.platformIcons) SDL_DestroyTexture(ui.platformIcons);
    for (int i = 0; i < 4; ++i) {
        destroyText(ui.slotLabels[i]);
        destroyText(ui.movieLabels[i]);
        destroyText(ui.tvLabels[i]);
        destroyText(ui.musicLabels[i]);
        if (ui.images[i]) SDL_DestroyTexture(ui.images[i]);
        if (ui.homeArtwork[i]) SDL_DestroyTexture(ui.homeArtwork[i]);
        if (ui.homeIcons[i]) SDL_DestroyTexture(ui.homeIcons[i]);
        if (ui.movieImages[i]) SDL_DestroyTexture(ui.movieImages[i]);
        if (ui.tvImages[i]) SDL_DestroyTexture(ui.tvImages[i]);
        if (ui.musicImages[i]) SDL_DestroyTexture(ui.musicImages[i]);
    }
    if (ui.headingFont) TTF_CloseFont(ui.headingFont);
    if (ui.musicTitleFont) TTF_CloseFont(ui.musicTitleFont);
    if (ui.labelFont) TTF_CloseFont(ui.labelFont);
    if (ui.parentLibraryFont) TTF_CloseFont(ui.parentLibraryFont);
    if (ui.footerFont) TTF_CloseFont(ui.footerFont);
    if (ui.renderer) SDL_DestroyRenderer(ui.renderer);
    if (ui.window) SDL_DestroyWindow(ui.window);
    if (ui.joystick) SDL_JoystickClose(ui.joystick);
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    ui = {};
}


void refreshMediaArtwork(UI& ui) {
    const auto clear = [](SDL_Texture*& texture) {
        if (texture) SDL_DestroyTexture(texture);
        texture = nullptr;
    };

    const auto& movies = KiddosServices::movies();
    const auto& playlists = KiddosServices::musicPlaylists();
    const auto& shows = KiddosServices::tvShows();
    const int movieStart = ui.mediaBrowser
        ? ui.mediaBrowser->movies.scrollOffset : 0;
    const int musicStart = ui.mediaBrowser
        ? ui.mediaBrowser->music.scrollOffset : 0;
    const int tvStart = ui.mediaBrowser
        ? ui.mediaBrowser->tvShows.scrollOffset : 0;

    for (int i = 0; i < 4; ++i) {
        const int movieIndex = movieStart + i;
        const int musicIndex = musicStart + i;
        const int tvIndex = tvStart + i;
        clear(ui.movieImages[i]);
        clear(ui.musicImages[i]);
        clear(ui.tvImages[i]);
        destroyText(ui.movieLabels[i]);
        destroyText(ui.musicLabels[i]);
        destroyText(ui.tvLabels[i]);

        if (movieIndex < static_cast<int>(movies.size()) &&
            !movies[static_cast<std::size_t>(movieIndex)].artwork.empty()) {
            const auto& path = movies[static_cast<std::size_t>(movieIndex)].artwork;
            ui.movieImages[i] = IMG_LoadTexture(ui.renderer, path.c_str());
            if (!ui.movieImages[i])
                std::fprintf(stderr, "KiddOS: movie artwork load failed (%s): %s\n",
                             path.c_str(), IMG_GetError());
        }
        if (movieIndex < static_cast<int>(movies.size()))
            ui.movieLabels[i] = makeArtworkCaption(
                ui, movies[static_cast<std::size_t>(movieIndex)].title);

        if (musicIndex < static_cast<int>(playlists.size()) &&
            !playlists[static_cast<std::size_t>(musicIndex)].artwork.empty()) {
            const auto& path = playlists[static_cast<std::size_t>(musicIndex)].artwork;
            ui.musicImages[i] = IMG_LoadTexture(ui.renderer, path.c_str());
            if (!ui.musicImages[i])
                std::fprintf(stderr, "KiddOS: playlist artwork load failed (%s): %s\n",
                             path.c_str(), IMG_GetError());
        }
        if (musicIndex < static_cast<int>(playlists.size()))
            ui.musicLabels[i] = makeArtworkCaption(
                ui, playlists[static_cast<std::size_t>(musicIndex)].title);

        if (tvIndex < static_cast<int>(shows.size()) &&
            !shows[static_cast<std::size_t>(tvIndex)].artwork.empty()) {
            const auto& path = shows[static_cast<std::size_t>(tvIndex)].artwork;
            ui.tvImages[i] = IMG_LoadTexture(ui.renderer, path.c_str());
            if (!ui.tvImages[i])
                std::fprintf(stderr, "KiddOS: TV artwork load failed (%s): %s\n",
                             path.c_str(), IMG_GetError());
        }
        if (tvIndex < static_cast<int>(shows.size()))
            ui.tvLabels[i] = makeArtworkCaption(
                ui, shows[static_cast<std::size_t>(tvIndex)].title);
    }

    refreshHomeArtwork(ui);
}

void refreshHomeArtwork(UI& ui) {
    const auto& games = KiddosServices::games();
    const auto& movies = KiddosServices::movies();
    const auto& playlists = KiddosServices::musicPlaylists();
    const auto& shows = KiddosServices::tvShows();

    const auto replace = [&](std::size_t index, const std::string& path) {
        SDL_Texture* next = path.empty()
            ? nullptr : IMG_LoadTexture(ui.renderer, path.c_str());
        if (!path.empty() && !next)
            std::fprintf(stderr, "KiddOS: Home artwork unavailable (%s): %s\n",
                         path.c_str(), IMG_GetError());
        if (ui.homeArtwork[index]) SDL_DestroyTexture(ui.homeArtwork[index]);
        ui.homeArtwork[index] = next;
    };

    replace(0, games.empty() || !games[0].available
        ? std::string() : games[0].image);
    replace(1, movies.empty() ? std::string() : movies[0].artwork);
    replace(2, playlists.empty() ? std::string() : playlists[0].artwork);
    replace(3, shows.empty() ? std::string() : shows[0].artwork);
}

void refreshMusicTrackArtwork(UI& ui, int playlistIndex,
                              int firstIndex, int playingTrack) {
    refreshMusicTrackList(ui, playlistIndex, firstIndex, playingTrack);
}

void refreshMusicTrackList(UI& ui, int playlistIndex,
                           int firstIndex, int playingTrack) {
    ui.musicCurrentTrackIndex = playingTrack;
    const auto& playlists = KiddosServices::musicPlaylists();
    const KiddosMusicPlaylist* playlist =
        playlistIndex >= 0 && playlistIndex < static_cast<int>(playlists.size())
            ? &playlists[static_cast<std::size_t>(playlistIndex)] : nullptr;
    if (ui.musicTrackCachePlaylist != playlistIndex) {
        for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot) {
            ui.musicTrackListIndices[slot] = -1;
            ui.musicTrackListMetadataPaths[slot].clear();
        }
        ui.musicTrackCachePlaylist = playlistIndex;
    }
    for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot) {
        const int index = firstIndex + slot;
        if (!playlist || index < 0 ||
            index >= static_cast<int>(playlist->tracks.size())) {
            if (ui.musicTrackListIndices[slot] != -1 ||
                ui.musicTrackListImages[slot] ||
                ui.musicTrackListTitles[slot].texture ||
                ui.musicTrackListArtists[slot].texture) {
                if (ui.musicTrackListImages[slot])
                    SDL_DestroyTexture(ui.musicTrackListImages[slot]);
                ui.musicTrackListImages[slot] = nullptr;
                ui.musicTrackListArtworkPaths[slot].clear();
                ui.musicTrackListMetadataPaths[slot].clear();
                destroyText(ui.musicTrackListTitles[slot]);
                destroyText(ui.musicTrackListArtists[slot]);
                ui.musicTrackListIndices[slot] = -1;
            }
            continue;
        }

        const auto& track = playlist->tracks[static_cast<std::size_t>(index)];
        const std::string artwork = KiddosServices::resolveMusicTrackArtwork(
            track, playlist->artwork);
        if (ui.musicTrackListIndices[slot] == index &&
            ui.musicTrackListMetadataPaths[slot] == track.path &&
            ui.musicTrackListArtworkPaths[slot] == artwork)
            continue;

        if (ui.musicTrackListImages[slot])
            SDL_DestroyTexture(ui.musicTrackListImages[slot]);
        ui.musicTrackListImages[slot] = nullptr;
        ui.musicTrackListArtworkPaths[slot] = artwork;
        if (!artwork.empty())
            ui.musicTrackListImages[slot] = IMG_LoadTexture(
                ui.renderer, artwork.c_str());
        if (!ui.musicTrackListImages[slot] && !playlist->artwork.empty() &&
            artwork != playlist->artwork)
            ui.musicTrackListImages[slot] = IMG_LoadTexture(
                ui.renderer, playlist->artwork.c_str());

        const auto metadata = KiddosServices::readMusicMetadata(track.path);
        const auto widthOf = [](TTF_Font* font, const std::string& value) {
            int width = 0;
            return TTF_SizeUTF8(font, value.c_str(), &width, nullptr) == 0
                ? width : 100000;
        };
        const std::string title = KiddosUI::fitMusicTrackText(
            track.title, 452,
            [&](const std::string& value) {
                return widthOf(ui.parentLibraryFont, value);
            });
        const std::string artist = KiddosUI::fitMusicTrackText(
            metadata.artist.empty() ? "Unknown artist" : metadata.artist, 452,
            [&](const std::string& value) {
                return widthOf(ui.footerFont, value);
            });
        destroyText(ui.musicTrackListTitles[slot]);
        destroyText(ui.musicTrackListArtists[slot]);
        ui.musicTrackListTitles[slot] = makeText(ui.renderer,
            ui.parentLibraryFont, title.c_str(), ui.palette.text);
        ui.musicTrackListArtists[slot] = makeText(ui.renderer,
            ui.footerFont, artist.c_str(), ui.palette.muted);
        ui.musicTrackListMetadataPaths[slot] = track.path;
        ui.musicTrackListIndices[slot] = index;
    }
    ui.musicTrackCacheStart = firstIndex;
}

bool openUI(UI& ui, bool initializeLibraryArtwork, bool logStartupPhases) {
    logUIStartupTiming(logStartupPhases, "ui-open-start");
    if (!KiddosUI::HomeHeaderLayout::configureTimezoneFromFile(
            "/storage/.config/kiddos/home-timezone.conf")) {
        std::fprintf(stderr,
            "KiddOS: home timezone unavailable; using system local time.\n");
    }
    ThemeSettingsStore themeStore;
    if (!themeStore.loadOrDefault(ui.themeIndex)) {
        ui.themeIndex = 0;
        std::fprintf(stderr,
            "KiddOS: theme settings unreadable; keeping Blue for this session.\n");
    }
    ui.palette = kiddosThemePalette(ui.themeIndex);
    ui.themeSelection = ui.themeIndex;
    logUIStartupTiming(logStartupPhases, "ui-theme-settings-ready");
    logUIStartupTiming(logStartupPhases, "ui-sdl-init-start");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "KiddOS: SDL init failed: %s\n", SDL_GetError());
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-sdl-init-ready");
    if (logStartupPhases) {
        const char* videoDriver = SDL_GetCurrentVideoDriver();
        std::fprintf(stderr, "KiddOS: boot-profile video-driver=%s\n",
                     videoDriver ? videoDriver : "unknown");
    }
    logUIStartupTiming(logStartupPhases, "ui-joystick-init-start");
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) != 0) {
        std::fprintf(stderr, "KiddOS: SDL joystick init failed: %s\n",
                     SDL_GetError());
        SDL_Quit();
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-joystick-init-ready");
    logUIStartupTiming(logStartupPhases, "ui-img-png-init-start");
    const int pngFlags = IMG_Init(IMG_INIT_PNG);
    logUIStartupTiming(logStartupPhases, "ui-img-png-init-finish");
    if (!(pngFlags & IMG_INIT_PNG)) {
        std::fprintf(stderr, "KiddOS: PNG init failed: %s\n", IMG_GetError());
        SDL_Quit();
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-img-jpeg-init-start");
    const int jpegFlags = IMG_Init(IMG_INIT_JPG);
    logUIStartupTiming(logStartupPhases, "ui-img-jpeg-init-finish");
    if (!(jpegFlags & IMG_INIT_JPG)) {
        std::fprintf(stderr, "KiddOS: JPEG artwork unavailable: %s\n", IMG_GetError());
    }
    logUIStartupTiming(logStartupPhases, "ui-ttf-init-start");
    if (TTF_Init() != 0) {
        std::fprintf(stderr, "KiddOS: TTF init failed: %s\n", TTF_GetError());
        IMG_Quit();
        SDL_Quit();
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-ttf-init-finish");
    logUIStartupTiming(logStartupPhases, "ui-sdl-libraries-ready");

    SDL_JoystickEventState(SDL_ENABLE);
    logUIStartupTiming(logStartupPhases, "ui-joystick-probe-start");
    const int joystickCount = SDL_NumJoysticks();
    if (joystickCount > 0) {
        ui.joystick = SDL_JoystickOpen(0);
        if (ui.joystick)
            std::printf("KiddOS: controller: %s\n", SDL_JoystickName(ui.joystick));
    }
    logUIStartupTiming(logStartupPhases, "ui-joystick-probe-finish");

    logUIStartupTiming(logStartupPhases, "ui-window-create-start");
    ui.window = SDL_CreateWindow("Retro KiddOS", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, 720, 720, SDL_WINDOW_SHOWN);
    if (!ui.window) {
        std::fprintf(stderr, "KiddOS: window failed: %s\n", SDL_GetError());
        closeUI(ui);
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-window-ready");

    logUIStartupTiming(logStartupPhases, "ui-renderer-create-start");
    ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_ACCELERATED);
    if (!ui.renderer)
        ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_SOFTWARE);
    if (!ui.renderer) {
        std::fprintf(stderr, "KiddOS: renderer failed: %s\n", SDL_GetError());
        closeUI(ui);
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-renderer-ready");

    // Let the first SDL presentation be the real Home frame. Decoding and
    // uploading a second 720x720 splash here delays Home on the startup path.
    if (!loadHomeIcons(ui)) {
        closeUI(ui);
        return false;
    }
    loadPlatformIcons(ui);

    if (!loadControllerIcons(ui)) {
        closeUI(ui);
        return false;
    }

    ui.homeSelectionFrame = createHomeSelectionFrame(ui.renderer);
    if (!ui.homeSelectionFrame)
        std::fprintf(stderr, "KiddOS: Selection frame unavailable\\n");
    logUIStartupTiming(logStartupPhases, "ui-home-controls-ready");

    const std::string homeBadgePath =
        KiddosServices::RuntimePaths::uiAsset("kiddos-home-badge.png");
    ui.homeBrandingBadgeSource = IMG_Load(homeBadgePath.c_str());
    if (!ui.homeBrandingBadgeSource) {
        std::fprintf(stderr, "KiddOS: Home branding badge failed to load: %s\n",
                     IMG_GetError());
        closeUI(ui);
        return false;
    }

    ui.headingFont = TTF_OpenFont(FONT, 38);
    ui.musicTitleFont = TTF_OpenFont(FONT, 30);
    ui.labelFont = TTF_OpenFont(FONT, 20);
    ui.parentLibraryFont = TTF_OpenFont(FONT, 28);
    ui.footerFont = TTF_OpenFont(FONT, 17);
    if (!ui.headingFont || !ui.musicTitleFont || !ui.labelFont || !ui.footerFont ||
        !ui.parentLibraryFont) {
        std::fprintf(stderr, "KiddOS: font open failed: %s\n", TTF_GetError());
        closeUI(ui);
        return false;
    }
    logUIStartupTiming(logStartupPhases, "ui-fonts-ready");

    const SDL_Color white = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;
    ui.subtitle = makeText(ui.renderer, ui.footerFont, "CHOOSE A GAME", muted);
    ui.movieSubtitle = makeText(ui.renderer, ui.footerFont, "CHOOSE A MOVIE", muted);
    ui.movieFooter = makeText(ui.renderer, ui.footerFont,
        "D-PAD MOVE   A PLAY   B BACK   START MENU", muted);
    ui.tvSubtitle = makeText(
        ui.renderer, ui.footerFont, "CHOOSE A SHOW", muted);
    ui.tvFooter = makeText(ui.renderer, ui.footerFont,
        "D-PAD MOVE   A OPEN   B BACK   START MENU", muted);
    ui.musicSubtitle = makeText(ui.renderer, ui.footerFont, "CHOOSE A SONG", muted);
    ui.musicFooter = makeText(ui.renderer, ui.footerFont,
        "D-PAD MOVE   A PLAY   B BACK   START MENU", muted);
    ui.musicNowPlayingTitle = makeText(ui.renderer, ui.musicTitleFont,
        "", white);
    ui.musicNowPlayingArtist = makeText(ui.renderer, ui.footerFont,
        "", muted);
    ui.musicNowPlayingElapsed = makeText(ui.renderer, ui.footerFont,
        "0:00", muted);
    ui.musicNowPlayingDuration = makeText(ui.renderer, ui.footerFont,
        "--:--", muted);
    ui.musicNowPlayingCount = makeText(ui.renderer, ui.footerFont,
        "1 / 1", muted);
    ui.musicNowPlayingSection = makeText(ui.renderer, ui.footerFont,
        "NOW PLAYING", muted);
    ui.musicTrackPlayingBadge = makeText(ui.renderer, ui.footerFont,
        "NOW PLAYING", ui.palette.background);
    for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot)
        ui.musicTrackListNoArtwork[slot] = makeText(
            ui.renderer, ui.footerFont, "NO ART", muted);
    constexpr const char* musicGlyphs[] = {
        "X", "L", "A", "R", "START", "B"
    };
    for (int i = 0; i < 6; ++i)
        ui.musicButtonGlyphs[i] = makeText(
            ui.renderer, ui.footerFont, musicGlyphs[i], white);
    ui.homeSubtitle = makeText(ui.renderer, ui.footerFont,
        "CHOOSE SOMETHING TO PLAY", muted);
    ui.homeLabels[0] = makeText(ui.renderer, ui.labelFont, "GAMES", white);
    ui.homeLabels[1] = makeText(ui.renderer, ui.labelFont, "MOVIES", white);
    ui.homeLabels[2] = makeText(ui.renderer, ui.labelFont, "MUSIC", white);
    ui.homeLabels[3] = makeText(ui.renderer, ui.labelFont, "TV SHOWS", white);
    ui.homeComingSoon[0] = makeText(ui.renderer, ui.footerFont,
        "", muted);
    ui.homeComingSoon[1] = makeText(ui.renderer, ui.footerFont,
        "", muted);
    ui.footer = makeText(ui.renderer, ui.footerFont,
        "D-PAD  MOVE     A  SELECT     START  MENU", muted);
    ui.selectedFooter = makeText(ui.renderer, ui.footerFont,
        "D-PAD MOVE   A SELECT   B BACK   START MENU", muted);
    ui.actionLabels[0] = makeText(ui.renderer, ui.labelFont, "PLAY", white);
    ui.actionLabels[1] = makeText(ui.renderer, ui.labelFont, "GAME INFO", white);
    ui.infoBody = makeText(ui.renderer, ui.labelFont,
        "Choose Play to start this game.", muted);

    ui.menuHeading = makeText(ui.renderer, ui.headingFont, "SYSTEM MENU", white);
    ui.menuItems[0] = makeText(ui.renderer, ui.parentLibraryFont, "Parent Mode", white);
    ui.menuItems[1] = makeText(ui.renderer, ui.parentLibraryFont, "Shut Down", white);
    ui.menuFooter = makeText(ui.renderer, ui.footerFont, "A  SELECT     B  BACK", muted);
    ui.confirmHeading = makeText(ui.renderer, ui.parentLibraryFont, "SHUT DOWN?", white);
    ui.confirmBody = makeText(ui.renderer, ui.parentLibraryFont,
        "Are you sure you want to turn off the system?", white);
    ui.pinPrompt = makeText(ui.renderer, ui.parentLibraryFont,
        "ENTER PARENT PIN", white);
    ui.pinFooter = makeText(ui.renderer, ui.footerFont,
        "D-PAD  EDIT     A  UNLOCK     B  BACK", muted);
    ui.pinError = makeText(ui.renderer, ui.parentLibraryFont,
        "INCORRECT PIN - TRY AGAIN", ui.palette.error);
    ui.parentHeading = makeText(ui.renderer, ui.headingFont,
        "PARENT CENTER", white);
    ui.parentFooter = makeText(ui.renderer, ui.footerFont,
        "UP/DOWN MOVE   A SELECT   B BACK", muted);
    ui.wifiHeading = makeText(ui.renderer, ui.headingFont,
        "WI-FI SETTINGS", white);
    ui.wifiPowerLabel = makeText(ui.renderer, ui.labelFont,
        "WI-FI POWER: UNKNOWN", muted);
    ui.wifiConnectionLabel = makeText(ui.renderer, ui.labelFont,
        "CONNECTION: UNKNOWN", muted);
    ui.wifiActionLabel = makeText(ui.renderer, ui.labelFont,
        "WI-FI POWER UNAVAILABLE", muted);
    ui.wifiFooter = makeText(ui.renderer, ui.footerFont,
        "UP/DOWN MOVE   A SELECT   B BACK", muted);

    if (initializeLibraryArtwork) {
        const SDL_Color slotLabelColor = ui.palette.muted;
        const auto& games = KiddosServices::games();
        for (int i = 0; i < 4; ++i) {
            const Game emptyGame{};
            const auto& game = i < static_cast<int>(games.size())
                ? games[static_cast<std::size_t>(i)] : emptyGame;
            if (game.available && !game.image.empty()) {
                ui.images[i] = IMG_LoadTexture(ui.renderer, game.image.c_str());
                if (!ui.images[i]) {
                    std::fprintf(stderr, "KiddOS: artwork unavailable for %s: %s\n",
                                 game.name.c_str(), IMG_GetError());
                }
            }
            const char* fallback = game.available ? "NO ARTWORK" : "EMPTY SLOT";
            if (!ui.images[i]) {
                ui.slotLabels[i] = makeText(
                    ui.renderer, ui.footerFont, fallback, slotLabelColor);
            }
        }
        refreshMediaArtwork(ui);
    }

    if (initializeLibraryArtwork)
        std::puts("KiddOS: game artwork loading complete.");
    std::fflush(stdout);
    applyUITheme(ui, ui.themeIndex);
    logUIStartupTiming(logStartupPhases, "ui-text-and-theme-ready");
    return true;
}

bool ensureParentCenterIcons(UI& ui) {
    if (!ui.renderer) return false;
    const std::array<std::string, 9> paths = {
        KiddosServices::RuntimePaths::uiAsset("games.png"),
        KiddosServices::RuntimePaths::uiAsset("movies.png"),
        KiddosServices::RuntimePaths::uiAsset("music.png"),
        KiddosServices::RuntimePaths::uiAsset("tv-shows.png"),
        KiddosServices::RuntimePaths::uiAsset("settings.png"),
        KiddosServices::RuntimePaths::uiAsset("settings.png"),
        KiddosServices::RuntimePaths::uiAsset("settings.png"),
        KiddosServices::RuntimePaths::uiAsset("lock.png"),
        KiddosServices::RuntimePaths::uiAsset("settings.png")
    };
    bool loaded = false;
    for (int index = 0; index < 9; ++index) {
        if (ui.parentMenuIcons[index]) continue;
        ui.parentMenuIcons[index] = IMG_LoadTexture(
            ui.renderer, paths[index].c_str());
        if (!ui.parentMenuIcons[index]) {
            std::fprintf(stderr, "KiddOS: Parent menu icon %s failed: %s\n",
                         paths[index].c_str(), IMG_GetError());
            return false;
        }
        SDL_SetTextureColorMod(ui.parentMenuIcons[index],
            ui.palette.accent.r, ui.palette.accent.g, ui.palette.accent.b);
        loaded = true;
    }
    if (loaded) logUIStartupTiming(true, "ui-parent-icons-ready");
    return true;
}
