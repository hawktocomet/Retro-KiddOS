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
                            SDL_Color cornerColor = {12, 18, 42, 255},
                            SDL_Color tileColor = {28, 38, 68, 255});
void drawArtworkRoundedFill(SDL_Renderer* renderer,
                            const SDL_Rect& rect, SDL_Color color,
                            int radius);
void drawArtworkTileCaption(SDL_Renderer* renderer,
                            const ArtworkTileRect& tile,
                            const ArtworkTileCaption& caption,
                            SDL_Color panelColor = {12, 18, 42, 224});
void drawArtworkTileSelection(SDL_Renderer* renderer,
                              const ArtworkTileRect& tile,
                              SDL_Texture* selectionFrame,
                              bool selected,
                              SDL_Color selectionColor = {80, 190, 255, 255});
void drawArtworkTileCategoryIcon(SDL_Renderer* renderer,
                                 const ArtworkTileRect& tile,
                                 SDL_Texture* categoryIcon,
                                 SDL_Color badgeColor = {12, 18, 42, 220});
void drawArtworkTilePlatformIcon(SDL_Renderer* renderer,
                                 const ArtworkTileRect& tile,
                                 SDL_Texture* platformIconSheet,
                                 int platformIconIndex,
                                 SDL_Color badgeColor = {12, 18, 42, 220});
void drawArtworkGrid(SDL_Renderer* renderer,
                     SDL_Texture* const artwork[4],
                     const ArtworkTileCaption captions[4],
                     int firstIndex, int itemCount, int selectedIndex,
                     SDL_Texture* selectionFrame,
                     int horizontalOffset = 0,
                     SDL_Color tileColor = {28, 38, 68, 255},
                     SDL_Color captionPanelColor = {12, 18, 42, 224},
                     SDL_Color selectionColor = {80, 190, 255, 255},
                     SDL_Color cornerColor = {12, 18, 42, 255});
void drawArtworkGridCategoryIcons(SDL_Renderer* renderer,
                                  SDL_Texture* categoryIcon,
                                  int firstIndex, int itemCount,
                                  int horizontalOffset = 0,
                                  SDL_Color badgeColor = {12, 18, 42, 220});

} // namespace KiddosUI
