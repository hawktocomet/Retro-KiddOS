// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"

void drawHome(UI& ui, int selected) {
    SDL_Renderer* r = ui.renderer;

    SDL_SetRenderDrawColor(r, 12, 18, 42, 255);
    SDL_RenderClear(r);

    drawKiddosHeader(ui);
    // Fixed home-screen slots: Game, Movie, Music, TV Show.
    SDL_Texture* art[4] = {
        ui.homeArtwork[0], ui.homeArtwork[1],
        ui.homeArtwork[2], ui.homeArtwork[3]
    };

    for (int i = 0; i < 4; ++i) {
        const KiddosUI::ArtworkTileRect tile =
            KiddosUI::artworkGridTileRect(i);
        KiddosUI::drawArtworkTileSurface(r, tile,
            ui.homeChooseMode[i] ? nullptr : art[i]);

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
                r, tile, ui.homeIcons[i]);
        }

        KiddosUI::drawArtworkTileSelection(
            r, tile, ui.homeSelectionFrame, i == selected);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
