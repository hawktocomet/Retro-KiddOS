// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "ArtworkGrid.hpp"
#include "SelectHoldOverlaySpec.hpp"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <algorithm>
#include <string>

namespace KiddosUI {

inline void drawSelectHoldOverlay(SDL_Renderer* renderer, TTF_Font* font,
                                  unsigned percent, SDL_Color panel,
                                  SDL_Color accent, SDL_Color text) {
    if (!renderer || !font) return;

    const SDL_Rect panelRect{kSelectHoldOverlayX, kSelectHoldOverlayY,
        kSelectHoldOverlayWidth, kSelectHoldOverlayHeight};
    const SDL_Rect track{kSelectHoldOverlayX + kSelectHoldOverlayBarX,
        kSelectHoldOverlayY + kSelectHoldOverlayBarY,
        kSelectHoldOverlayBarWidth, kSelectHoldOverlayBarHeight};
    const int fillWidth = static_cast<int>(
        selectHoldOverlayFillWidth(percent));

    SDL_BlendMode previousBlend = SDL_BLENDMODE_NONE;
    (void)SDL_GetRenderDrawBlendMode(renderer, &previousBlend);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    panel.a = 240;
    drawArtworkRoundedFill(renderer, panelRect, panel,
                           kSelectHoldOverlayRadius);

    SDL_Surface* labelSurface = TTF_RenderUTF8_Blended(
        font, kSelectHoldOverlayLabel, text);
    if (labelSurface) {
        SDL_Texture* labelTexture =
            SDL_CreateTextureFromSurface(renderer, labelSurface);
        if (labelTexture) {
            const SDL_Rect label{
                360 - labelSurface->w / 2,
                kSelectHoldOverlayY + 8,
                labelSurface->w, labelSurface->h};
            SDL_RenderCopy(renderer, labelTexture, nullptr, &label);
            SDL_DestroyTexture(labelTexture);
        }
        SDL_FreeSurface(labelSurface);
    }

    SDL_Color trackColor = panel;
    trackColor.a = 255;
    drawArtworkRoundedFill(renderer, track, trackColor,
                           kSelectHoldOverlayBarRadius);
    if (fillWidth > 0) {
        SDL_Rect fill = track;
        fill.w = fillWidth;
        drawArtworkRoundedFill(renderer, fill, accent,
            std::min(kSelectHoldOverlayBarRadius, fillWidth / 2));
    }
    SDL_SetRenderDrawBlendMode(renderer, previousBlend);
}

// RetroArch owns the gameplay display, so the same hold card is prepared as
// fixed 720x720 overlay frames and switched through RetroArch's overlay API.
inline bool saveSelectHoldOverlayFrame(
    const std::string& path, const std::string& fontPath,
    SDL_Color panel, SDL_Color accent, SDL_Color text, unsigned percent,
    const std::string& bezelPath = {}, bool showHoldCard = true) {
    bool initializedTtf = false;
    if (!TTF_WasInit()) {
        if (TTF_Init() != 0) return false;
        initializedTtf = true;
    }
    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0) {
        if (initializedTtf) TTF_Quit();
        return false;
    }

    TTF_Font* font = TTF_OpenFont(fontPath.c_str(), 17);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, 720, 720, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface
        ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    bool ok = font && renderer;
    if (ok) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        if (!bezelPath.empty()) {
            SDL_Surface* bezel = IMG_Load(bezelPath.c_str());
            SDL_Texture* bezelTexture = bezel
                ? SDL_CreateTextureFromSurface(renderer, bezel) : nullptr;
            if (bezelTexture) {
                SDL_SetTextureBlendMode(bezelTexture, SDL_BLENDMODE_BLEND);
                const SDL_Rect target{0, 0, 720, 720};
                if (SDL_RenderCopy(renderer, bezelTexture, nullptr,
                                   &target) != 0)
                    ok = false;
                SDL_DestroyTexture(bezelTexture);
            } else {
                ok = false;
            }
            if (bezel) SDL_FreeSurface(bezel);
        }
        if (ok) {
            if (showHoldCard)
                drawSelectHoldOverlay(renderer, font, percent, panel, accent,
                                      text);
            SDL_RenderPresent(renderer);
            ok = IMG_SavePNG(surface, path.c_str()) == 0;
        }
    }
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_FreeSurface(surface);
    if (font) TTF_CloseFont(font);
    IMG_Quit();
    if (initializedTtf) TTF_Quit();
    return ok;
}

} // namespace KiddosUI
