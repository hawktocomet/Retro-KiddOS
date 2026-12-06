// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "UI.hpp"
#include "../services/ThemeSettingsStore.hpp"
#include "ArtworkGrid.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicArtworkResolver.hpp"
#include "../services/MusicMetadataReader.hpp"
#include "../screens/MusicTrackTextLayout.hpp"


#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>

#include "../services/GameCatalog.hpp"
#include "../services/BatteryService.hpp"
#include "../services/WifiService.hpp"
#include "../services/WifiPowerPreferenceStore.hpp"
#include "../services/MovieCatalog.hpp"
#include "../services/TVShowCatalog.hpp"

static const char* BASE = "/storage/roms/.kiddos";
static const char* FONT = "/storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf";


static bool roundedRectContains(float px, float py,
                                float x, float y, float w, float h,
                                float radius) {
    const float qx = std::fabs(px - (x + w * 0.5f)) -
                     (w * 0.5f - radius);
    const float qy = std::fabs(py - (y + h * 0.5f)) -
                     (h * 0.5f - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    const float distance = std::min(std::max(qx, qy), 0.0f) +
                           std::sqrt(ox * ox + oy * oy);
    return distance <= radius;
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
                    const bool outer =
                        roundedRectContains(px, py, 0, 0, 358, 320, 26);
                    const bool inner =
                        roundedRectContains(px, py, 10, 10, 338, 300, 16);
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
    const char* movePath =
        "/storage/roms/.kiddos-ui-assets/arrows-move.png";
    const char* selectPath =
        "/storage/roms/.kiddos-ui-assets/circle-letter-a.png";

    ui.controllerMoveIcon = IMG_LoadTexture(ui.renderer, movePath);
    if (!ui.controllerMoveIcon) {
        std::fprintf(stderr, "KiddOS: Could not load MOVE icon: %s\\n",
                     IMG_GetError());
        return false;
    }

    ui.controllerSelectIcon = IMG_LoadTexture(ui.renderer, selectPath);
    if (!ui.controllerSelectIcon) {
        std::fprintf(stderr, "KiddOS: Could not load SELECT icon: %s\\n",
                     IMG_GetError());
        return false;
    }

    std::fprintf(stderr, "KiddOS: Tabler controller icons loaded\\n");
    return true;
}

static bool loadHomeIcons(UI& ui) {
    const char* paths[4] = {
        "/storage/roms/.kiddos-ui-assets/games.png",
        "/storage/roms/.kiddos-ui-assets/movies.png",
        "/storage/roms/.kiddos-ui-assets/music.png",
        "/storage/roms/.kiddos-ui-assets/tv-shows.png"
    };

    for (int i = 0; i < 4; ++i) {
        ui.homeIcons[i] = IMG_LoadTexture(ui.renderer, paths[i]);
        if (!ui.homeIcons[i]) {
            std::fprintf(stderr, "KiddOS: Home icon %s failed to load: %s\n",
                         paths[i], IMG_GetError());
            return false;
        }
        SDL_SetTextureColorMod(ui.homeIcons[i], 255, 255, 255);
    }
    std::fprintf(stderr, "KiddOS: All four CC0 home icons loaded\n");
    return true;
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
    char helperPath[512];
    std::snprintf(helperPath, sizeof(helperPath),
                  "%s/wifi_helper.py", BASE);

    const KiddosServices::WifiScanResult result =
        KiddosServices::loadWifiNetworks(helperPath, scan);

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

    char helperPath[512];
    std::snprintf(helperPath, sizeof(helperPath),
                  "%s/wifi_helper.py", BASE);

    if (!KiddosServices::startWifiConnection(
            ui.wifi.connection, helperPath, network, password)) {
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

    char helperPath[512];
    std::snprintf(helperPath, sizeof(helperPath),
                  "%s/wifi_helper.py", BASE);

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

    const char* power = !ui.wifi.powerKnown ? "WI-FI POWER: UNKNOWN" :
                        ui.wifi.powered ? "WI-FI POWER: ON" :
                                         "WI-FI POWER: OFF";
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
    const char* action = ui.wifi.commandError ? "WI-FI CHANGE FAILED" :
                         !ui.wifi.powerKnown ? "WI-FI POWER UNAVAILABLE" :
                         ui.wifi.powered ? "A  TURN WI-FI OFF" :
                                          "A  TURN WI-FI ON";

    ui.wifiPowerLabel = makeText(ui.renderer, ui.labelFont, power,
        !ui.wifi.powerKnown ? muted : ui.wifi.powered ? green : muted);
    ui.wifiConnectionLabel = makeText(ui.renderer, ui.labelFont,
        connection.c_str(), ui.wifi.status == WifiStatus::Connected ? green : muted);
    ui.wifiActionLabel = makeText(ui.renderer, ui.labelFont, action,
        ui.wifi.commandError ? red : white);
}

void refreshWifiSettings(UI& ui) {
    updateWifiStatus(ui);
    refreshWifiMenuText(ui);
}

void toggleWifiPower(UI& ui) {
    if (!ui.wifi.powerKnown) {
        ui.wifi.commandError = true;
        refreshWifiMenuText(ui);
        return;
    }

    const bool requestedPower = !ui.wifi.powered;
    ui.wifi.commandError = !KiddosServices::setWifiPower(requestedPower);

    // ConnMan updates its reported technology state asynchronously.
    for (int attempt = 0; attempt < 10; ++attempt) {
        SDL_Delay(100);
        updateWifiStatus(ui);
        if (ui.wifi.powerKnown &&
            ui.wifi.powered == requestedPower) {
            break;
        }
    }

    ui.status.lastPoll = 0;
    updateWifiStatus(ui);
    if (!ui.wifi.commandError &&
        (!ui.wifi.powerKnown || ui.wifi.powered != requestedPower))
        ui.wifi.commandError = true;
    WifiPowerPreferenceStore preference;
    if (!ui.wifi.commandError && !preference.save(requestedPower)) {
        (void)KiddosServices::setWifiPower(!requestedPower);
        ui.wifi.commandError = true;
        SDL_Delay(100);
        updateWifiStatus(ui);
    }
    refreshWifiMenuText(ui);
}

void updateBattery(UI& ui) {
    Uint32 now = SDL_GetTicks();
    if (ui.status.lastPoll != 0 && now - ui.status.lastPoll < 5000)
        return;
    ui.status.lastPoll = now;
    updateWifiStatus(ui);

    const KiddosServices::BatteryReading reading =
        KiddosServices::readBattery();
    if (reading.capacityValid)
        ui.status.batteryPercent = reading.percent;
    ui.status.externalPower = reading.externalPower;

    destroyText(ui.batteryLabel);
    if (ui.status.batteryPercent >= 0) {
        char label[16];
        std::snprintf(label, sizeof(label), "%d%%", ui.status.batteryPercent);
        SDL_Color color = ui.status.batteryPercent <= 15
            ? ui.palette.error : ui.palette.text;
        ui.batteryLabel = makeText(
            ui.renderer, ui.footerFont, label, color);
    }
}

static int batteryStatusX(const UI& ui) {
    const int labelWidth = ui.batteryLabel.texture
        ? ui.batteryLabel.w : 0;
    const int labelX = 704 - labelWidth;
    return labelX - 42;
}

static void drawWifiStatus(UI& ui);

void drawSimplePanel(UI& ui) {
    SDL_SetRenderDrawColor(ui.renderer, ui.palette.background.r,
        ui.palette.background.g, ui.palette.background.b, 255);
    SDL_RenderClear(ui.renderer);
}

void drawKiddosHeader(UI& ui, bool showNavigationHints) {
    SDL_Renderer* r = ui.renderer;
    const SDL_Color muted = ui.palette.muted;

    if (ui.brandingEmblem) {
        SDL_Rect emblem = {20, 20, 96, 64};
        SDL_RenderCopy(r, ui.brandingEmblem, nullptr, &emblem);
    }

    constexpr int brandTextX = 120;
    drawText(r, ui.heading, brandTextX + ui.heading.w / 2,
             52 - ui.heading.h / 2);

    if (!showNavigationHints) {
        drawBattery(ui);
        return;
    }

    int moveTextWidth = 0, moveTextHeight = 0;
    int selectTextWidth = 0, selectTextHeight = 0;
    TTF_SizeUTF8(ui.footerFont, "MOVE", &moveTextWidth, &moveTextHeight);
    TTF_SizeUTF8(ui.footerFont, "SELECT", &selectTextWidth, &selectTextHeight);

    constexpr int hintIconSize = 26;
    constexpr int iconTextGap = 6;
    constexpr int hintGroupGap = 20;
    const int moveIconX = brandTextX + ui.heading.w + 24;
    const int moveTextX = moveIconX + hintIconSize + iconTextGap;
    const int selectIconX = moveTextX + moveTextWidth + hintGroupGap;
    const int selectTextX = selectIconX + hintIconSize + iconTextGap;

    if (ui.controllerMoveIcon) {
        SDL_Rect moveIcon = {moveIconX, 38, hintIconSize, hintIconSize};
        SDL_RenderCopy(r, ui.controllerMoveIcon, nullptr, &moveIcon);
    }
    drawTextAt(r, ui.footerFont, "MOVE", moveTextX, 42, muted);

    if (ui.controllerSelectIcon) {
        SDL_Rect selectIcon = {selectIconX, 38, hintIconSize, hintIconSize};
        SDL_RenderCopy(r, ui.controllerSelectIcon, nullptr, &selectIcon);
    }
    drawTextAt(r, ui.footerFont, "SELECT", selectTextX, 42, muted);

    drawBattery(ui);
}

void drawCollectionHeader(UI& ui, const char* category,
                          int firstIndex, int itemCount,
                          const char* backHint,
                          bool showNavigationHints) {
    drawKiddosHeader(ui, showNavigationHints);
    const std::string label = category ? category : "COLLECTION";
    if (ui.collectionHeaderValue != label || !ui.collectionHeader.texture) {
        destroyText(ui.collectionHeader);
            ui.collectionHeader = makeText(ui.renderer, ui.footerFont,
            label.c_str(), ui.palette.muted);
        ui.collectionHeaderValue = label;
    }
    drawText(ui.renderer, ui.collectionHeader, 360, 72);
    const std::string back = backHint ? backHint : "B HOME";
    if (!back.empty()) {
        if (ui.collectionBackHintValue != back ||
            !ui.collectionBackHint.texture) {
            destroyText(ui.collectionBackHint);
            ui.collectionBackHint = makeText(ui.renderer, ui.footerFont,
                back.c_str(), ui.palette.muted);
            ui.collectionBackHintValue = back;
        }
        drawText(ui.renderer, ui.collectionBackHint, 622, 72);
    }

    const int pages = itemCount > 0
        ? (itemCount + KiddosUI::kArtworkGridPageSize - 1) /
            KiddosUI::kArtworkGridPageSize
        : 0;
    if (pages <= 1) return;

    SDL_Renderer* renderer = ui.renderer;
    const int currentPage = std::clamp(firstIndex /
        KiddosUI::kArtworkGridPageSize, 0, pages - 1);
    if (pages <= 7) {
        constexpr int dot = 4;
        constexpr int gap = 9;
        const int width = pages * dot + (pages - 1) * gap;
        for (int page = 0; page < pages; ++page) {
            const SDL_Rect marker{
                360 - width / 2 + page * (dot + gap), 85, dot, dot
            };
            const SDL_Color color = page == currentPage
                ? ui.palette.accent : ui.palette.panel;
            SDL_SetRenderDrawColor(renderer, color.r, color.g,
                                   color.b, color.a);
            SDL_RenderFillRect(renderer, &marker);
        }
    } else {
        constexpr int width = 72;
        const SDL_Rect track{324, 86, width, 2};
        SDL_SetRenderDrawColor(renderer, ui.palette.panel.r,
            ui.palette.panel.g, ui.palette.panel.b, 255);
        SDL_RenderFillRect(renderer, &track);
        const int markerX = track.x + (width - 12) * currentPage /
            std::max(1, pages - 1);
        const SDL_Rect marker{markerX, track.y - 1, 12, 4};
        SDL_SetRenderDrawColor(renderer, ui.palette.accent.r,
            ui.palette.accent.g, ui.palette.accent.b, 255);
        SDL_RenderFillRect(renderer, &marker);
    }
}

void drawHomeCollectionHeader(UI& ui) {
    // Choose & Play collections share Home's header only. Subheadings,
    // pagination text, and extra hints crowd the existing tile layout.
    drawKiddosHeader(ui);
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

void drawBattery(UI& ui) {
    drawWifiStatus(ui);
    if (ui.status.batteryPercent < 0) return;

    SDL_Renderer* r = ui.renderer;
    const int x = batteryStatusX(ui);
    const int y = 42;

    SDL_Color color = ui.status.batteryPercent <= 15
        ? ui.palette.error : ui.palette.muted;

    SDL_Rect outline = {x, y, 27, 14};
    SDL_Rect cap = {x + 27, y + 4, 3, 6};
    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
    SDL_RenderDrawRect(r, &outline);
    SDL_RenderFillRect(r, &cap);

    int fillWidth = (ui.status.batteryPercent * 21) / 100;
    if (fillWidth > 0) {
        SDL_Rect fill = {x + 3, y + 3, fillWidth, 8};
        SDL_SetRenderDrawColor(r, color.r, color.g, color.b, 255);
        SDL_RenderFillRect(r, &fill);
    }

    if (ui.status.externalPower) {
        // Bright, larger charging bolt for visibility at a glance.
        SDL_SetRenderDrawColor(r, ui.palette.warning.r,
            ui.palette.warning.g, ui.palette.warning.b, 255);
        SDL_RenderDrawLine(r, x + 17, y + 1, x + 10, y + 8);
        SDL_RenderDrawLine(r, x + 10, y + 8, x + 15, y + 8);
        SDL_RenderDrawLine(r, x + 15, y + 8, x + 10, y + 14);
        SDL_RenderDrawLine(r, x + 18, y + 1, x + 11, y + 8);
    }

    if (ui.batteryLabel.texture) {
        SDL_Rect dst = {
            704 - ui.batteryLabel.w,
            y + (14 - ui.batteryLabel.h) / 2,
            ui.batteryLabel.w,
            ui.batteryLabel.h
        };
        SDL_RenderCopy(r, ui.batteryLabel.texture, nullptr, &dst);
    }
}

void drawHardwareNotice(UI& ui) {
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

static void drawWifiStatus(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    SDL_Color color = ui.palette.muted;

    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);

    // Wi-Fi shares the battery/controller header centerline.
    const int x = batteryStatusX(ui) - 30;
    const int y = 42;
    const SDL_Point outer[] = {
        {x, y + 4}, {x + 4, y + 1}, {x + 9, y}, 
        {x + 14, y + 1}, {x + 18, y + 4}
    };
    const SDL_Point middle[] = {
        {x + 4, y + 8}, {x + 8, y + 5},
        {x + 11, y + 5}, {x + 15, y + 8}
    };
    const SDL_Point inner[] = {
        {x + 7, y + 12}, {x + 9, y + 10}, {x + 12, y + 12}
    };

    SDL_RenderDrawLines(r, outer, sizeof(outer) / sizeof(outer[0]));
    SDL_RenderDrawLines(r, middle, sizeof(middle) / sizeof(middle[0]));
    SDL_RenderDrawLines(r, inner, sizeof(inner) / sizeof(inner[0]));

    SDL_Rect dot = {x + 9, y + 14, 3, 3};
    SDL_RenderFillRect(r, &dot);

    if (ui.wifi.status == WifiStatus::Disconnected) {
        SDL_SetRenderDrawColor(r, ui.palette.error.r, ui.palette.error.g,
            ui.palette.error.b, 255);
        SDL_RenderDrawLine(r, x, y, x + 18, y + 17);
    }
}

void applyUITheme(UI& ui, int themeIndex) {
    const int nextTheme = std::clamp(themeIndex, 0, 7);
    ui.themeIndex = nextTheme;
    ui.palette = kiddosThemePalette(ui.themeIndex);
    if (ui.headingFont && ui.renderer) {
        auto replace = [&](Text& target, TTF_Font* font,
                           const char* value, SDL_Color color) {
            destroyText(target);
            target = makeText(ui.renderer, font, value, color);
        };
        const SDL_Color text = ui.palette.text;
        const SDL_Color muted = ui.palette.muted;
        replace(ui.heading, ui.headingFont, "Retro KiddOS", ui.palette.accent);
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
            "X", "L", "A", "R", "Y", "START", "B"
        };
        for (int i = 0; i < 7; ++i)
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

        if (!ui.collectionHeaderValue.empty()) {
            replace(ui.collectionHeader, ui.footerFont,
                ui.collectionHeaderValue.c_str(), muted);
        }
        if (!ui.collectionBackHintValue.empty()) {
            replace(ui.collectionBackHint, ui.footerFont,
                ui.collectionBackHintValue.c_str(), muted);
        }
        if (ui.status.batteryPercent >= 0) {
            char battery[16];
            std::snprintf(battery, sizeof(battery), "%d%%",
                          ui.status.batteryPercent);
            replace(ui.batteryLabel, ui.footerFont, battery,
                ui.status.batteryPercent <= 15
                    ? ui.palette.error : ui.palette.text);
        }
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
    destroyText(ui.heading);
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
    for (int i = 0; i < 7; ++i) destroyText(ui.musicButtonGlyphs[i]);
    if (ui.musicArtwork) SDL_DestroyTexture(ui.musicArtwork);
    if (ui.brandingEmblem) SDL_DestroyTexture(ui.brandingEmblem);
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
    destroyText(ui.batteryLabel);
    destroyText(ui.collectionHeader);
    destroyText(ui.collectionBackHint);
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

    const auto replaceHomeArtwork = [&](std::size_t index,
                                        const std::string& path) {
        SDL_Texture* next = path.empty()
            ? nullptr : IMG_LoadTexture(ui.renderer, path.c_str());
        if (!path.empty() && !next)
            std::fprintf(stderr, "KiddOS: Home media artwork unavailable (%s): %s\n",
                         path.c_str(), IMG_GetError());
        if (ui.homeArtwork[index]) SDL_DestroyTexture(ui.homeArtwork[index]);
        ui.homeArtwork[index] = next;
    };
    replaceHomeArtwork(1, movies.empty() ? std::string() : movies[0].artwork);
    replaceHomeArtwork(2, playlists.empty() ? std::string() : playlists[0].artwork);
    replaceHomeArtwork(3, shows.empty() ? std::string() : shows[0].artwork);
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
            metadata.title.empty() ? track.title : metadata.title, 452,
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

bool openUI(UI& ui) {
    ThemeSettingsStore themeStore;
    if (!themeStore.loadOrDefault(ui.themeIndex)) {
        ui.themeIndex = 0;
        std::fprintf(stderr,
            "KiddOS: theme settings unreadable; keeping Blue for this session.\n");
    }
    ui.palette = kiddosThemePalette(ui.themeIndex);
    ui.themeSelection = ui.themeIndex;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "KiddOS: SDL init failed: %s\n", SDL_GetError());
        return false;
    }
    if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
        std::fprintf(stderr, "KiddOS: PNG init failed: %s\n", IMG_GetError());
        SDL_Quit();
        return false;
    }
    if (!(IMG_Init(IMG_INIT_JPG) & IMG_INIT_JPG)) {
        std::fprintf(stderr, "KiddOS: JPEG artwork unavailable: %s\n", IMG_GetError());
    }
    if (TTF_Init() != 0) {
        std::fprintf(stderr, "KiddOS: TTF init failed: %s\n", TTF_GetError());
        IMG_Quit();
        SDL_Quit();
        return false;
    }

    SDL_JoystickEventState(SDL_ENABLE);
    if (SDL_NumJoysticks() > 0) {
        ui.joystick = SDL_JoystickOpen(0);
        if (ui.joystick)
            std::printf("KiddOS: controller: %s\n", SDL_JoystickName(ui.joystick));
    }

    ui.window = SDL_CreateWindow("Retro KiddOS", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, 720, 720, SDL_WINDOW_SHOWN);
    if (!ui.window) {
        std::fprintf(stderr, "KiddOS: window failed: %s\n", SDL_GetError());
        closeUI(ui);
        return false;
    }

    ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_ACCELERATED);
    if (!ui.renderer)
        ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_SOFTWARE);
    if (!ui.renderer) {
        std::fprintf(stderr, "KiddOS: renderer failed: %s\n", SDL_GetError());
        closeUI(ui);
        return false;
    }

    if (!loadHomeIcons(ui)) {
        closeUI(ui);
        return false;
    }

    if (!loadControllerIcons(ui)) {
        closeUI(ui);
        return false;
    }

    ui.homeSelectionFrame = createHomeSelectionFrame(ui.renderer);
    if (!ui.homeSelectionFrame)
        std::fprintf(stderr, "KiddOS: Selection frame unavailable\\n");

    const char* emblemPath =
        "/storage/roms/.kiddos-ui-assets/retro-kiddos-emblem.png";
    ui.brandingEmblem = IMG_LoadTexture(ui.renderer, emblemPath);
    if (!ui.brandingEmblem) {
        std::fprintf(stderr, "KiddOS: Branding emblem failed to load: %s\n",
                     IMG_GetError());
        closeUI(ui);
        return false;
    }

    const char* parentIconPaths[9] = {
        "/storage/roms/.kiddos-ui-assets/games.png",
        "/storage/roms/.kiddos-ui-assets/movies.png",
        "/storage/roms/.kiddos-ui-assets/music.png",
        "/storage/roms/.kiddos-ui-assets/tv-shows.png",
        "/storage/roms/.kiddos-ui-assets/settings.png",
        "/storage/roms/.kiddos-ui-assets/settings.png",
        "/storage/roms/.kiddos-ui-assets/settings.png",
        "/storage/roms/.kiddos-ui-assets/lock.png",
        "/storage/roms/.kiddos-ui-assets/settings.png"
    };
    for (int i = 0; i < 9; ++i) {
        ui.parentMenuIcons[i] =
            IMG_LoadTexture(ui.renderer, parentIconPaths[i]);
        if (!ui.parentMenuIcons[i]) {
            std::fprintf(stderr, "KiddOS: Parent menu icon %s failed: %s\n",
                         parentIconPaths[i], IMG_GetError());
            closeUI(ui);
            return false;
        }
        SDL_SetTextureColorMod(ui.parentMenuIcons[i], 255, 255, 255);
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

    const SDL_Color white = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;
    ui.heading = makeText(ui.renderer, ui.headingFont, "Retro KiddOS",
                          ui.palette.accent);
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
        "X", "L", "A", "R", "Y", "START", "B"
    };
    for (int i = 0; i < 7; ++i)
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

    std::puts("KiddOS: game artwork loading complete.");
    std::fflush(stdout);
    applyUITheme(ui, ui.themeIndex);
    return true;
}
