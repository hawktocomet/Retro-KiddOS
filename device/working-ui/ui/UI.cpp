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
#include <string>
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
    const KiddosServices::WifiReading reading =
        KiddosServices::readWifiStatus();

    const auto& previous = ui.wifi.lastReading;
    const bool changed = !ui.wifi.statusProbeLogged ||
        reading.status != previous.status ||
        reading.powerKnown != previous.powerKnown ||
        reading.powered != previous.powered ||
        reading.commandSucceeded != previous.commandSucceeded ||
        reading.commandTimedOut != previous.commandTimedOut ||
        reading.technologyFound != previous.technologyFound ||
        reading.commandExitCode != previous.commandExitCode;
    if (changed) {
        const char* connection =
            reading.status == WifiStatus::Connected ? "connected" :
            reading.status == WifiStatus::Disconnected ? "disconnected" :
                                                        "unknown";
        KiddosServices::recordWifiDiagnostic(
            std::string("status-probe exit=") +
            std::to_string(reading.commandExitCode) +
            " timed-out=" + (reading.commandTimedOut ? "1" : "0") +
            " technology=" + (reading.technologyFound ? "present" : "missing") +
            " power-known=" + (reading.powerKnown ? "1" : "0") +
            " powered=" + (reading.powered ? "1" : "0") +
            " connection=" + connection);
    }
    ui.wifi.lastReading = reading;
    ui.wifi.statusProbeLogged = true;

    ui.wifi.status = reading.status;
    ui.wifi.powerKnown = reading.powerKnown;
    if (reading.powerKnown)
        ui.wifi.powered = reading.powered;
    const KiddosServices::WifiInterfaceInfo interfaceInfo =
        KiddosServices::readWifiInterfaceInfo();
    ui.wifi.ipAddress = interfaceInfo.ipAddress;
    ui.wifi.macAddress = interfaceInfo.macAddress;
}

bool loadWifiNetworks(UI& ui, bool scan) {
    const KiddosServices::WifiScanResult result =
        KiddosServices::loadWifiNetworks(
            KiddosServices::RuntimePaths::kSystemWifiHelper, scan);

    if (!result.success()) {
        switch (result.error) {
            case KiddosServices::WifiScanError::StartFailed:
                ui.wifi.listMessage = "COULD NOT START WI-FI HELPER";
                break;
            case KiddosServices::WifiScanError::HelperFailed:
                ui.wifi.listMessage = "WI-FI HELPER FAILED";
                break;
            case KiddosServices::WifiScanError::ScanFailed:
                ui.wifi.listMessage = "WI-FI SCAN FAILED";
                break;
            case KiddosServices::WifiScanError::None:
                break;
        }
        return false;
    }

    ui.wifi.networks = result.networks;
    ui.wifi.selectedRow = 0;
    ui.wifi.scrollOffset = 0;
    ui.wifi.listMessage = ui.wifi.networks.empty()
        ? "NO NETWORKS FOUND"
        : "";

    return true;
}

void startWifiConnection(UI& ui, const WifiNetwork& network,
                                const std::string& password) {
    ui.wifi.needsPassword = false;

    if (!KiddosServices::startWifiConnection(
            ui.wifi.connection,
            KiddosServices::RuntimePaths::kSystemWifiHelper,
            network, password)) {
        ui.wifi.listMessage = "COULD NOT START CONNECTION";
        return;
    }

    ui.wifi.listMessage = "CONNECTING...";
}

void refreshWifiMenuText(UI& ui);

void pollWifiConnection(UI& ui) {
    const KiddosServices::WifiConnectionResult result =
        KiddosServices::pollWifiConnection(ui.wifi.connection);

    if (result == KiddosServices::WifiConnectionResult::Running ||
        result == KiddosServices::WifiConnectionResult::Idle)
        return;

    if (result == KiddosServices::WifiConnectionResult::NeedsPassword) {
        ui.wifi.needsPassword = true;
        ui.wifi.listMessage = "PASSWORD REQUIRED";
        return;
    }

    const int selectedRow = ui.wifi.selectedRow;
    const int scrollOffset = ui.wifi.scrollOffset;

    updateWifiStatus(ui);
    refreshWifiMenuText(ui);

    if (loadWifiNetworks(ui, false)) {
        const int itemCount = 2 + static_cast<int>(ui.wifi.networks.size());
        constexpr int visibleRows = 4;

        ui.wifi.selectedRow = std::min(
            selectedRow, std::max(0, itemCount - 1));
        ui.wifi.scrollOffset = std::min(
            scrollOffset, std::max(0, itemCount - visibleRows));

        if (ui.wifi.selectedRow < ui.wifi.scrollOffset)
            ui.wifi.scrollOffset = ui.wifi.selectedRow;
        if (ui.wifi.selectedRow >= ui.wifi.scrollOffset + visibleRows)
            ui.wifi.scrollOffset =
                ui.wifi.selectedRow - visibleRows + 1;
    }

    if (result == KiddosServices::WifiConnectionResult::Connected)
        ui.wifi.listMessage = "CONNECTED";
    else
        ui.wifi.listMessage = "CONNECTION FAILED - TRY AGAIN";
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

    const char* powerState = KiddosServices::wifiPowerDisplayLabel(
        ui.wifi.pagePhase, ui.wifi.powerKnown, ui.wifi.powered);
    const std::string power = std::string("WI-FI POWER: ") + powerState;
    int signalStrength = -1;
    for (const auto& network : ui.wifi.networks) {
        if (network.state == "online" || network.state == "ready") {
            signalStrength = network.strength;
            break;
        }
    }
    std::string connection =
        ui.wifi.status == WifiStatus::Connected ? "CONNECTION: CONNECTED" :
        ui.wifi.status == WifiStatus::Disconnected ? "CONNECTION: NOT CONNECTED" :
                                                    "CONNECTION: UNKNOWN";
    if (ui.wifi.status == WifiStatus::Connected && signalStrength >= 0)
        connection += "   SIGNAL " + std::to_string(signalStrength) + "%";
    const bool changing = ui.wifi.pendingPowerRequest ||
        ui.wifi.powerChange.pid > 0 || ui.wifi.powerVerificationPending;
    const char* action = changing ? "WI-FI CHANGE IN PROGRESS..." :
        ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Initializing
            ? "A  ENABLE WI-FI WHEN READY" :
        ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Failed
            ? "A  RETRY NETWORK STARTUP" :
        ui.wifi.commandError ? "WI-FI CHANGE FAILED - A TO RETRY" :
        ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready &&
                !ui.wifi.powerKnown
            ? "A  RETRY NETWORK STARTUP" :
        !ui.wifi.powerKnown ? "A  START WI-FI SERVICES" :
        ui.wifi.powered ? "A  TURN WI-FI OFF" : "A  TURN WI-FI ON";

    ui.wifiPowerLabel = makeText(ui.renderer, ui.labelFont, power.c_str(),
        ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready &&
                ui.wifi.powerKnown && ui.wifi.powered ? green : muted);
    ui.wifiConnectionLabel = makeText(ui.renderer, ui.labelFont,
        connection.c_str(), ui.wifi.status == WifiStatus::Connected ? green : muted);
    ui.wifiActionLabel = makeText(ui.renderer, ui.labelFont, action,
        ui.wifi.commandError ? red : white);
}

void refreshWifiSettings(UI& ui) {
    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready)
        updateWifiStatus(ui);
    refreshWifiMenuText(ui);
}

namespace {

void failWifiStartup(UI& ui, const char* message) {
    KiddosServices::recordWifiDiagnostic(
        std::string("ui service-start failed message=") + message);
    ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Failed;
    ui.wifi.commandError = true;
    ui.wifi.serviceStatusDeadline = 0;
    ui.wifi.listMessage = message;
    refreshWifiMenuText(ui);
}

void failWifiPowerRequest(UI& ui, const char* message) {
    KiddosServices::recordWifiDiagnostic(
        std::string("ui radio-request failed message=") + message);
    ui.wifi.pendingPowerRequest = false;
    ui.wifi.powerCommandIssued = false;
    ui.wifi.powerVerificationPending = false;
    ui.wifi.commandError = true;
    ui.wifi.listMessage = message;
    refreshWifiMenuText(ui);
}

void beginWifiStartup(UI& ui) {
    KiddosServices::recordWifiDiagnostic("ui service-start callback begin");
    ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Initializing;
    ui.wifi.powerKnown = false;
    ui.wifi.commandError = false;
    ui.wifi.serviceStatusDeadline = 0;
    ui.wifi.listMessage = "STARTING NETWORK SERVICES...";
    if (!KiddosServices::startWifiServicesAsync(ui.wifi.serviceStartup))
        failWifiStartup(ui, "NETWORK START FAILED - PRESS A TO RETRY");
    refreshWifiMenuText(ui);
}

void finishWifiPowerRequest(UI& ui) {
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
    (void)loadWifiNetworks(ui, requestedPower);
    refreshWifiMenuText(ui);
}

void beginWifiPowerRequest(UI& ui) {
    if (!ui.wifi.pendingPowerRequest || ui.wifi.powerCommandIssued ||
        ui.wifi.powerVerificationPending)
        return;
    if (ui.wifi.powerKnown &&
        ui.wifi.powered == ui.wifi.pendingPowerEnabled) {
        KiddosServices::recordWifiDiagnostic("ui radio-request already-at-requested-state");
        finishWifiPowerRequest(ui);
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
    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready) {
        refreshWifiSettings(ui);
        (void)loadWifiNetworks(ui, false);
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
            ui.wifi.serviceStatusDeadline = now + 5000U;
            ui.wifi.nextServiceStatusPoll = now;
        }

        if (ui.wifi.serviceStatusDeadline == 0 ||
            !SDL_TICKS_PASSED(now, ui.wifi.nextServiceStatusPoll))
            return;
        updateWifiStatus(ui);
        if (ui.wifi.powerKnown) {
            ui.wifi.pagePhase = KiddosServices::WifiPagePhase::Ready;
            ui.wifi.serviceStatusDeadline = 0;
            ui.wifi.commandError = false;
            if (!ui.wifi.pendingPowerRequest)
                (void)loadWifiNetworks(ui, false);
            refreshWifiMenuText(ui);
            beginWifiPowerRequest(ui);
        } else if (SDL_TICKS_PASSED(now, ui.wifi.serviceStatusDeadline)) {
            failWifiStartup(ui,
                "WI-FI RADIO NOT READY - PRESS A TO RETRY");
            return;
        } else {
            ui.wifi.nextServiceStatusPoll = now + 250U;
        }
    }

    if (ui.wifi.pagePhase != KiddosServices::WifiPagePhase::Ready)
        return;

    if (ui.wifi.powerChange.pid > 0) {
        const auto result = KiddosServices::pollWifiOperation(ui.wifi.powerChange);
        if (result == KiddosServices::WifiOperationResult::Running)
            return;
        if (result != KiddosServices::WifiOperationResult::Succeeded) {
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
        ui.wifi.powerVerificationPending = true;
        ui.wifi.powerVerificationDeadline = now + 15000U;
        ui.wifi.nextPowerStatusPoll = now;
    }

    if (ui.wifi.powerVerificationPending &&
        SDL_TICKS_PASSED(now, ui.wifi.nextPowerStatusPoll)) {
        updateWifiStatus(ui);
        if (ui.wifi.powerKnown &&
            ui.wifi.powered == ui.wifi.pendingPowerEnabled) {
            finishWifiPowerRequest(ui);
            return;
        }
        if (SDL_TICKS_PASSED(now, ui.wifi.powerVerificationDeadline)) {
            failWifiPowerRequest(ui,
                "WI-FI RADIO DID NOT RESPOND - PRESS A TO RETRY");
            return;
        }
        ui.wifi.nextPowerStatusPoll = now + 250U;
    }

    beginWifiPowerRequest(ui);
}

void cancelWifiServices(UI& ui) {
    KiddosServices::cancelWifiOperation(ui.wifi.serviceStartup);
    KiddosServices::cancelWifiOperation(ui.wifi.powerChange);
}

void toggleWifiPower(UI& ui) {
    if (ui.wifi.pendingPowerRequest || ui.wifi.powerChange.pid > 0 ||
        ui.wifi.powerVerificationPending) {
        ui.wifi.listMessage = "WI-FI CHANGE IN PROGRESS...";
        refreshWifiMenuText(ui);
        return;
    }
    const auto action = KiddosServices::wifiToggleAction(
        ui.wifi.pagePhase, ui.wifi.powerKnown, ui.wifi.powered);
    const char* actionName =
        action == KiddosServices::WifiToggleAction::StartAndEnable
            ? "start-and-enable" :
        action == KiddosServices::WifiToggleAction::QueueEnable
            ? "queue-enable" :
        action == KiddosServices::WifiToggleAction::Enable
            ? "enable" : "disable";
    KiddosServices::recordWifiDiagnostic(
        std::string("ui toggle callback action=") + actionName +
        " phase=" + std::to_string(static_cast<int>(ui.wifi.pagePhase)) +
        " power-known=" + (ui.wifi.powerKnown ? "1" : "0") +
        " powered=" + (ui.wifi.powered ? "1" : "0"));
    if (action == KiddosServices::WifiToggleAction::QueueEnable) {
        ui.wifi.pendingPowerRequest = true;
        ui.wifi.pendingPowerEnabled = true;
        ui.wifi.commandError = false;
        ui.wifi.listMessage = "WI-FI WILL ENABLE WHEN READY...";
        refreshWifiMenuText(ui);
        return;
    }
    if (action == KiddosServices::WifiToggleAction::StartAndEnable) {
        ui.wifi.pendingPowerRequest = true;
        ui.wifi.pendingPowerEnabled = true;
        beginWifiStartup(ui);
        return;
    }

    ui.wifi.pendingPowerRequest = true;
    ui.wifi.pendingPowerEnabled =
        action == KiddosServices::WifiToggleAction::Enable;
    beginWifiPowerRequest(ui);
}

void updateBattery(UI& ui) {
    Uint32 now = SDL_GetTicks();
    if (ui.status.lastPoll != 0 && now - ui.status.lastPoll < 5000)
        return;
    ui.status.lastPoll = now;
    if (ui.wifi.pagePhase == KiddosServices::WifiPagePhase::Ready)
        updateWifiStatus(ui);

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
