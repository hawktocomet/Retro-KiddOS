// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "ArtworkGridLayout.hpp"

#include <SDL.h>

namespace KiddosUI {

struct ArtworkTileCaption {
    SDL_Texture* texture = nullptr;
    int width = 0;
    int height = 0;
};

void drawArtworkTileSurface(SDL_Renderer* renderer,
                            const ArtworkTileRect& tile,
                            SDL_Texture* artwork,
                            SDL_Color cornerColor = {12, 18, 42, 255});
void drawArtworkRoundedFill(SDL_Renderer* renderer,
                            const SDL_Rect& rect, SDL_Color color,
                            int radius);
void drawArtworkTileCaption(SDL_Renderer* renderer,
                            const ArtworkTileRect& tile,
                            const ArtworkTileCaption& caption);
void drawArtworkTileSelection(SDL_Renderer* renderer,
                              const ArtworkTileRect& tile,
                              SDL_Texture* selectionFrame,
                              bool selected);
void drawArtworkTileCategoryIcon(SDL_Renderer* renderer,
                                 const ArtworkTileRect& tile,
                                 SDL_Texture* categoryIcon);
void drawArtworkGrid(SDL_Renderer* renderer,
                     SDL_Texture* const artwork[4],
                     const ArtworkTileCaption captions[4],
                     int firstIndex, int itemCount, int selectedIndex,
                     SDL_Texture* selectionFrame,
                     int horizontalOffset = 0);
void drawArtworkGridCategoryIcons(SDL_Renderer* renderer,
                                  SDL_Texture* categoryIcon,
                                  int firstIndex, int itemCount,
                                  int horizontalOffset = 0);

} // namespace KiddosUI
