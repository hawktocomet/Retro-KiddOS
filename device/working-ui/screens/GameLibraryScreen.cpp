// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../services/GameCatalog.hpp"
#include "../services/GameDisplayProfileStore.hpp"

namespace {

bool arcadeVerticalIconPreference() {
    static bool loaded = false;
    static bool vertical = false;
    static std::uint32_t checkedAt = 0;
    const std::uint32_t now = SDL_GetTicks();
    if (!loaded || static_cast<std::uint32_t>(now - checkedAt) >= 1000) {
        KiddosGames::GameDisplayProfile profile;
        KiddosGames::GameDisplayProfileStore store;
        if (store.profileForPlatform("arcade", profile))
            vertical = profile.arcadeOrientation ==
                KiddosGames::ArcadeOrientation::Vertical;
        checkedAt = now;
        loaded = true;
    }
    return vertical;
}

} // namespace

void drawUI(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;
    const auto& games = KiddosServices::games();
    const int pageStart = ui.mediaBrowser
        ? ui.mediaBrowser->games.scrollOffset : 0;
    const int slide = artworkPageOffset(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Games);
    KiddosUI::drawArtworkGrid(r, ui.images, nullptr, pageStart,
        static_cast<int>(games.size()), selected, ui.homeSelectionFrame,
        slide, ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[0], pageStart,
        static_cast<int>(games.size()), slide,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 220});
    if (ui.platformIcons) {
        const bool arcadeVertical = arcadeVerticalIconPreference();
        for (int cell = 0; cell < KiddosUI::kArtworkGridPageSize; ++cell) {
            const int gameIndex = pageStart + cell;
            if (gameIndex < 0 || gameIndex >= static_cast<int>(games.size()))
                continue;
            KiddosUI::ArtworkTileRect tile =
                KiddosUI::artworkGridTileRect(cell);
            tile.x += slide;
            const int iconIndex = KiddosUI::artworkPlatformIconIndex(
                games[static_cast<std::size_t>(gameIndex)].platform,
                arcadeVertical);
            KiddosUI::drawArtworkTilePlatformIcon(
                r, tile, ui.platformIcons, iconIndex,
                {ui.palette.background.r, ui.palette.background.g,
                 ui.palette.background.b, 220});
        }
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

static const char* platformName(const std::string& platform) {
    if (platform == "gb") return "GAME BOY";
    if (platform == "gbc") return "GAME BOY COLOR";
    if (platform == "gba") return "GAME BOY ADVANCE";
    if (platform == "nes") return "NINTENDO ENTERTAINMENT SYSTEM";
    if (platform == "snes") return "SUPER NINTENDO";
    if (platform == "genesis") return "SEGA GENESIS / MEGA DRIVE";
    if (platform == "ngp" || platform == "ngpc") return "NEO GEO POCKET";
    if (platform == "arcade") return "ARCADE";
    return "GAME";
}

void updateSelectedGameText(UI& ui, int selected) {
    const SDL_Color white = ui.palette.text;
    const SDL_Color muted = ui.palette.muted;

    destroyText(ui.selectedTitle);
    destroyText(ui.selectedPlatform);
    const auto& games = KiddosServices::games();
    const bool available = selected >= 0 &&
        selected < static_cast<int>(games.size()) &&
        games[static_cast<std::size_t>(selected)].available;
    const Game emptyGame{};
    const auto& game = available
        ? games[static_cast<std::size_t>(selected)] : emptyGame;
    ui.selectedTitle = makeText(
        ui.renderer, ui.labelFont,
        available ? game.name.c_str() : "EMPTY SLOT", white);
    ui.selectedPlatform = makeText(
        ui.renderer, ui.footerFont,
        available ? platformName(game.platform) : "", muted);
}


void refreshGameArtwork(UI& ui) {
    SDL_Texture* nextImages[4] = {};
    SDL_Texture* nextHomeArtwork = nullptr;
    Text nextLabels[4];
    const auto& games = KiddosServices::games();
    const int pageStart = ui.mediaBrowser
        ? ui.mediaBrowser->games.scrollOffset : 0;

    // Prepare all replacement resources before touching the visible ones.
    for (int i = 0; i < 4; ++i) {
        const Game emptyGame{};
        const int gameIndex = pageStart + i;
        const auto& game = gameIndex < static_cast<int>(games.size())
            ? games[static_cast<std::size_t>(gameIndex)] : emptyGame;
        if (game.available && !game.image.empty()) {
            nextImages[i] =
                IMG_LoadTexture(ui.renderer, game.image.c_str());

            if (!nextImages[i]) {
                std::fprintf(stderr,
                    "KiddOS: refreshed artwork unavailable for %s: %s\n",
                    game.name.c_str(), IMG_GetError());
            }
        }

        if (game.available)
            nextLabels[i] = makeArtworkCaption(ui, game.name);
    }

    if (!games.empty() && games[0].available && !games[0].image.empty()) {
        nextHomeArtwork = IMG_LoadTexture(
            ui.renderer, games[0].image.c_str());
        if (!nextHomeArtwork)
            std::fprintf(stderr,
                "KiddOS: Home game artwork unavailable for %s: %s\n",
                games[0].name.c_str(), IMG_GetError());
    }

    // Swap the complete set on the SDL/UI thread.
    for (int i = 0; i < 4; ++i) {
        if (ui.images[i])
            SDL_DestroyTexture(ui.images[i]);
        destroyText(ui.slotLabels[i]);

        ui.images[i] = nextImages[i];
        ui.slotLabels[i] = nextLabels[i];
    }

    if (ui.homeArtwork[0]) SDL_DestroyTexture(ui.homeArtwork[0]);
    ui.homeArtwork[0] = nextHomeArtwork;

    std::puts("KiddOS: game carousel artwork refreshed.");
    std::fflush(stdout);
}


void drawSelectedGame(UI& ui, int selected, int action) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::Navigation);
    drawText(r, ui.selectedTitle, 360, 133);

    if (ui.images[selected]) {
        int iw = 0, ih = 0;
        if (SDL_QueryTexture(ui.images[selected], nullptr, nullptr, &iw, &ih) == 0 &&
            iw > 0 && ih > 0) {
            const float scale = std::min(280.0f / iw, 350.0f / ih);
            SDL_Rect image = {
                88 + (280 - static_cast<int>(iw * scale)) / 2,
                205 + (350 - static_cast<int>(ih * scale)) / 2,
                static_cast<int>(iw * scale), static_cast<int>(ih * scale)
            };
            SDL_RenderCopy(r, ui.images[selected], nullptr, &image);
        }
    } else {
        drawText(r, ui.slotLabels[selected], 228,
                 380 - ui.slotLabels[selected].h / 2);
    }

    const SDL_Rect items[2] = {
        {408, 286, 205, 76},
        {408, 388, 205, 76}
    };

    for (int i = 0; i < 2; ++i) {
        SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g, ui.palette.panel.b, 255);
        SDL_RenderFillRect(r, &items[i]);

        if (i == action) {
            SDL_SetRenderDrawColor(r, ui.palette.accent.r, ui.palette.accent.g, ui.palette.accent.b, 255);
            for (int n = 0; n < 5; ++n) {
                SDL_Rect outline = {
                    items[i].x - n, items[i].y - n,
                    items[i].w + n * 2, items[i].h + n * 2
                };
                SDL_RenderDrawRect(r, &outline);
            }
        }
        drawText(r, ui.actionLabels[i], 510, items[i].y + 25);
    }

    drawText(r, ui.selectedFooter, 360, 625);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawGameInfo(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::GameInfo);
    drawTextAt(r, ui.headingFont, "GAME INFORMATION", 258, 112,
               ui.palette.text);
    drawText(r, ui.selectedTitle, 360, 235);
    drawText(r, ui.selectedPlatform, 360, 295);
    drawText(r, ui.infoBody, 360, 390);
    drawText(r, ui.menuFooter, 360, 625);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
