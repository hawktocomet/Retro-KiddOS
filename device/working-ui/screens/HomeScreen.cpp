// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"

void drawHome(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;

    SDL_SetRenderDrawColor(r, ui.palette.background.r, ui.palette.background.g,
        ui.palette.background.b, 255);
    SDL_RenderClear(r);

    drawSharedHeader(ui, KiddosUI::HeaderContext::Home);
    // Fixed home-screen slots: Game, Movie, Music, TV Show.
    SDL_Texture* art[4] = {
        ui.homeArtwork[0], ui.homeArtwork[1],
        ui.homeArtwork[2], ui.homeArtwork[3]
    };

    for (int i = 0; i < 4; ++i) {
        const KiddosUI::ArtworkTileRect tile =
            KiddosUI::artworkGridTileRect(i);
        KiddosUI::drawArtworkTileSurface(r, tile,
            ui.homeChooseMode[i] ? nullptr : art[i],
            ui.palette.background, ui.palette.panel);

        if (ui.homeChooseMode[i]) {
            if (ui.homeIcons[i]) {
                SDL_Rect categoryIcon{
                    tile.x + (tile.width - 116) / 2,
                    tile.y + 50,
                    116, 116
                };
                SDL_RenderCopy(r, ui.homeIcons[i], nullptr, &categoryIcon);
            }
            drawText(r, ui.homeLabels[i], tile.x + tile.width / 2,
                     tile.y + 192);
        }

        if (!ui.homeChooseMode[i] && ui.homeIcons[i]) {
            KiddosUI::drawArtworkTileCategoryIcon(
                r, tile, ui.homeIcons[i],
                {ui.palette.background.r, ui.palette.background.g,
                 ui.palette.background.b, 220});
        }

        if (!ui.homeAvailable[i]) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, ui.palette.background.r,
                ui.palette.background.g, ui.palette.background.b, 190);
            const SDL_Rect disabledTile{tile.x, tile.y,
                                        tile.width, tile.height};
            SDL_RenderFillRect(r, &disabledTile);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
            drawTextAt(r, ui.parentLibraryFont, "EMPTY",
                tile.x + 117, tile.y + 145, ui.palette.muted);
            drawTextAt(r, ui.footerFont,
                i == 0 ? "NO GAMES INSTALLED" :
                i == 1 ? "NO MOVIES INSTALLED" :
                i == 2 ? "NO PLAYLISTS INSTALLED" : "NO TV SEASONS INSTALLED",
                tile.x + 18, tile.y + 185, ui.palette.muted);
        }

        KiddosUI::drawArtworkTileSelection(
            r, tile, ui.homeSelectionFrame, i == selected,
            ui.palette.accent);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
