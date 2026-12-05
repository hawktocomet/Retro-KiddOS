// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/UI.hpp"

#include <algorithm>
#include <cmath>


static void maskHomeTileCorners(SDL_Renderer* r, const SDL_Rect& rect,
                                int radius) {
    SDL_SetRenderDrawColor(r, 12, 18, 42, 255);
    for (int y = 0; y < radius; ++y) {
        for (int x = 0; x < radius; ++x) {
            const int dx = radius - x;
            const int dy = radius - y;
            if (dx * dx + dy * dy <= radius * radius)
                continue;
            SDL_RenderDrawPoint(r, rect.x + x, rect.y + y);
            SDL_RenderDrawPoint(r, rect.x + rect.w - 1 - x, rect.y + y);
            SDL_RenderDrawPoint(r, rect.x + x, rect.y + rect.h - 1 - y);
            SDL_RenderDrawPoint(r, rect.x + rect.w - 1 - x,
                                rect.y + rect.h - 1 - y);
        }
    }
}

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
    const SDL_Color muted = {155, 177, 215, 255};

    SDL_SetRenderDrawColor(r, 12, 18, 42, 255);
    SDL_RenderClear(r);

    // Brand lockup: wordmark is centered to the right of the emblem.
    if (ui.brandingEmblem) {
        SDL_Rect emblem = {20, 20, 96, 64};
        SDL_RenderCopy(r, ui.brandingEmblem, nullptr, &emblem);
    }
    // Brand lockup: keep the wordmark snug against the emblem.
    constexpr int brandTextX = 120;
    drawText(r, ui.heading, brandTextX + ui.heading.w / 2,
             52 - ui.heading.h / 2);

    // Controller hints form one compact, evenly spaced group after the wordmark.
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

    const SDL_Rect tiles[4] = {
        {16, 92, 338, 300},
        {366, 92, 338, 300},
        {16, 404, 338, 300},
        {366, 404, 338, 300}
    };
    // Fixed home-screen slots: Game, Movie, Music, TV Show.
    SDL_Texture* art[4] = {
        ui.homeArtwork[0], ui.homeArtwork[1],
        ui.homeArtwork[2], ui.homeArtwork[3]
    };

    for (int i = 0; i < 4; ++i) {
        const SDL_Rect tile = tiles[i];
        SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
        SDL_RenderFillRect(r, &tile);

        if (ui.homeChooseMode[i]) {
            if (ui.homeIcons[i]) {
                SDL_Rect categoryIcon{
                    tile.x + (tile.w - 116) / 2,
                    tile.y + 50,
                    116, 116
                };
                SDL_RenderCopy(r, ui.homeIcons[i], nullptr, &categoryIcon);
            }
            drawText(r, ui.homeLabels[i], tile.x + tile.w / 2,
                     tile.y + 192);
        } else if (art[i]) {
            int w = 0, h = 0;
            if (SDL_QueryTexture(art[i], nullptr, nullptr, &w, &h) == 0 &&
                w > 0 && h > 0) {
                SDL_Rect crop = {0, 0, w, h};
                const float targetRatio =
                    static_cast<float>(tile.w) / tile.h;
                const float sourceRatio = static_cast<float>(w) / h;
                if (sourceRatio > targetRatio) {
                    crop.w = static_cast<int>(h * targetRatio);
                    crop.x = (w - crop.w) / 2;
                } else {
                    crop.h = static_cast<int>(w / targetRatio);
                    crop.y = (h - crop.h) / 2;
                }
                SDL_RenderCopy(r, art[i], &crop, &tile);
            }
        }

        maskHomeTileCorners(r, tile, 16);

        if (!ui.homeChooseMode[i] && ui.homeIcons[i]) {
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(r, 12, 18, 42, 220);
            SDL_Rect badge = {
                tile.x + tile.w - 80,
                tile.y + tile.h - 80,
                68, 68
            };
            drawRoundedRectFilled(r, badge, 17);
            SDL_Rect icon = {
                badge.x + 10, badge.y + 10, 48, 48
            };
            SDL_RenderCopy(r, ui.homeIcons[i], nullptr, &icon);
            SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
        }

        if (i == selected && ui.homeSelectionFrame) {
            // Smooth antialiased rounded frame; center remains transparent.
            SDL_Rect frame = {
                tile.x - 10, tile.y - 10,
                tile.w + 20, tile.h + 20
            };
            SDL_RenderCopy(r, ui.homeSelectionFrame, nullptr, &frame);
        }
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
