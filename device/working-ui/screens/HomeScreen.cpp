// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"

#include <algorithm>
#include <cmath>

static void drawRoundedRectFilled(SDL_Renderer* r, const SDL_Rect& rect,
                                  int radius) {
    radius = std::max(0, std::min(radius,
        std::min(rect.w, rect.h) / 2));
    for (int row = 0; row < rect.h; ++row) {
        const int edge = std::min(row, rect.h - 1 - row);
        int inset = 0;
        if (edge < radius) {
            const int dy = radius - edge;
            inset = radius - static_cast<int>(
                std::floor(std::sqrt(radius * radius - dy * dy)));
        }
        SDL_RenderDrawLine(r, rect.x + inset, rect.y + row,
                           rect.x + rect.w - 1 - inset, rect.y + row);
    }
}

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
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 12, 18, 42, 220);
            SDL_Rect badge = {
                tile.x + tile.width - 80,
                tile.y + tile.height - 80,
                68, 68
            };
            drawRoundedRectFilled(r, badge, 17);
            SDL_Rect icon = {
                badge.x + 10, badge.y + 10, 48, 48
            };
            SDL_RenderCopy(r, ui.homeIcons[i], nullptr, &icon);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        }

        KiddosUI::drawArtworkTileSelection(
            r, tile, ui.homeSelectionFrame, i == selected);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
