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

inline void drawSystemOverlayCard(SDL_Renderer* renderer, TTF_Font* font,
                                  const char* labelText, unsigned percent,
                                  SDL_Color panel, SDL_Color accent, SDL_Color text,
                                  int originX = kSelectHoldOverlayX,
                                  int originY = kSelectHoldOverlayY) {
    if (!renderer || !font) return;

    const SDL_Rect panelRect{originX, originY,
        kSelectHoldOverlayWidth, kSelectHoldOverlayHeight};
    const SDL_Rect track{originX + kSelectHoldOverlayBarX,
        originY + kSelectHoldOverlayBarY,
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
        font, labelText, text);
    if (labelSurface) {
        SDL_Texture* labelTexture =
            SDL_CreateTextureFromSurface(renderer, labelSurface);
        if (labelTexture) {
            const SDL_Rect label{
                originX + kSelectHoldOverlayWidth / 2 - labelSurface->w / 2,
                originY + 8,
                labelSurface->w, labelSurface->h};
            SDL_RenderCopy(renderer, labelTexture, nullptr, &label);
            SDL_DestroyTexture(labelTexture);
        }
        SDL_FreeSurface(labelSurface);
    }

    SDL_Color trackColor{
        systemOverlayTrackChannel(panel.r, text.r),
        systemOverlayTrackChannel(panel.g, text.g),
        systemOverlayTrackChannel(panel.b, text.b), 255};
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

inline void drawSelectHoldOverlay(SDL_Renderer* renderer, TTF_Font* font,
                                  unsigned percent, SDL_Color panel,
                                  SDL_Color accent, SDL_Color text) {
    drawSystemOverlayCard(renderer, font, kSelectHoldOverlayLabel, percent,
                          panel, accent, text);
}

// Rasterize the same card into a compact RGBA texture for in-game rendering.
inline bool renderSystemOverlayPixels(const std::string& fontPath,
    const std::string& label, unsigned percent, SDL_Color panel,
    SDL_Color accent, SDL_Color text, std::string& pixels) {
    const bool initializeTtf = !TTF_WasInit();
    if (initializeTtf && TTF_Init() != 0) return false;
    TTF_Font* font = TTF_OpenFont(fontPath.c_str(), 17);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0,
        kSelectHoldOverlayWidth, kSelectHoldOverlayHeight, 32,
        SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface
        ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    bool ok = font && renderer;
    if (ok) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        drawSystemOverlayCard(renderer, font, label.c_str(), percent,
                              panel, accent, text, 0, 0);
        SDL_RenderPresent(renderer);
        ok = SDL_LockSurface(surface) == 0;
        if (ok) {
            pixels.clear();
            const auto* row = static_cast<const char*>(surface->pixels);
            for (int y = 0; y < kSelectHoldOverlayHeight; ++y)
                pixels.append(row + y * surface->pitch,
                              kSelectHoldOverlayWidth * 4);
            SDL_UnlockSurface(surface);
        }
    }
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_FreeSurface(surface);
    if (font) TTF_CloseFont(font);
    if (initializeTtf) TTF_Quit();
    return ok;
}

// RetroArch owns the gameplay display, so the same hold card is prepared as
// fixed 720x720 overlay frames and switched through RetroArch's overlay API.
inline bool saveSelectHoldOverlayFrame(
    const std::string& path, const std::string& fontPath,
    SDL_Color panel, SDL_Color accent, SDL_Color text, unsigned percent,
    bool showHoldCard = true) {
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
