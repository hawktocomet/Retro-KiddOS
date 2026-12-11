// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "ArtworkGrid.hpp"

#include <algorithm>
#include <cmath>

namespace KiddosUI {
namespace {
void maskRoundedCorners(SDL_Renderer* renderer,
                        const SDL_Rect& rect, int radius,
                        SDL_Color cornerColor) {
    SDL_SetRenderDrawColor(renderer, cornerColor.r,
        cornerColor.g, cornerColor.b, cornerColor.a);
    for (int y = 0; y < radius; ++y) {
        for (int x = 0; x < radius; ++x) {
            const int dx = radius - x;
            const int dy = radius - y;
            if (dx * dx + dy * dy <= radius * radius) continue;
            SDL_RenderDrawPoint(renderer, rect.x + x, rect.y + y);
            SDL_RenderDrawPoint(renderer, rect.x + rect.w - 1 - x,
                                rect.y + y);
            SDL_RenderDrawPoint(renderer, rect.x + x,
                                rect.y + rect.h - 1 - y);
            SDL_RenderDrawPoint(renderer, rect.x + rect.w - 1 - x,
                                rect.y + rect.h - 1 - y);
        }
    }
}

SDL_Rect toSDLRect(const ArtworkTileRect& tile) {
    return {tile.x, tile.y, tile.width, tile.height};
}

void drawRoundedBadge(SDL_Renderer* renderer, const SDL_Rect& rect,
                      int radius, SDL_Color color) {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawArtworkRoundedFill(renderer, rect, color, radius);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}
} // namespace

void drawArtworkRoundedFill(SDL_Renderer* renderer, const SDL_Rect& rect,
                            SDL_Color color, int radius) {
    if (!renderer || rect.w <= 0 || rect.h <= 0) return;
    radius = std::max(0, std::min(radius,
        std::min(rect.w, rect.h) / 2));
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int row = 0; row < rect.h; ++row) {
        const int edge = std::min(row, rect.h - 1 - row);
        int inset = 0;
        if (edge < radius) {
            const int dy = radius - edge;
            inset = radius - static_cast<int>(std::floor(
                std::sqrt(radius * radius - dy * dy)));
        }
        SDL_RenderDrawLine(renderer, rect.x + inset, rect.y + row,
                           rect.x + rect.w - 1 - inset, rect.y + row);
    }
}

void drawArtworkTileSurface(SDL_Renderer* renderer,
                            const ArtworkTileRect& tile,
                            SDL_Texture* artwork,
                            SDL_Color cornerColor,
                            SDL_Color tileColor) {
    if (!renderer || tile.width <= 0 || tile.height <= 0) return;
    const SDL_Rect target = toSDLRect(tile);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawArtworkRoundedFill(renderer, target, tileColor, 16);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    int sourceWidth = 0;
    int sourceHeight = 0;
    if (artwork && SDL_QueryTexture(artwork, nullptr, nullptr,
            &sourceWidth, &sourceHeight) == 0 &&
        sourceWidth > 0 && sourceHeight > 0) {
        const ArtworkTileRect contained = artworkContainRect(
            tile, sourceWidth, sourceHeight);
        const SDL_Rect destination = toSDLRect(contained);
        SDL_RenderCopy(renderer, artwork, nullptr, &destination);
    }
    // Preserve the requested complement background outside contained art and
    // at the tile's rounded corners. This keeps portrait and square covers
    // undistorted while retaining the established card geometry.
    maskRoundedCorners(renderer, target, 16, cornerColor);
}

void drawArtworkTileCaption(SDL_Renderer* renderer,
                            const ArtworkTileRect& tile,
                            const ArtworkTileCaption& caption,
                            SDL_Color panelColor) {
    if (!renderer || !caption.texture || caption.width <= 0 ||
        caption.height <= 0)
        return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, panelColor.r, panelColor.g,
        panelColor.b, panelColor.a);
    const SDL_Rect panel{tile.x + 10, tile.y + tile.height - 56,
                         tile.width - 20, 44};
    SDL_RenderFillRect(renderer, &panel);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    const int maxWidth = panel.w - 24;
    const float scale = caption.width > maxWidth
        ? static_cast<float>(maxWidth) / caption.width : 1.0f;
    const int width = std::max(1, static_cast<int>(caption.width * scale));
    const int height = std::max(1, static_cast<int>(caption.height * scale));
    const SDL_Rect destination{
        panel.x + (panel.w - width) / 2,
        panel.y + (panel.h - height) / 2,
        width, height
    };
    SDL_RenderCopy(renderer, caption.texture, nullptr, &destination);
}

void drawArtworkTileSelection(SDL_Renderer* renderer,
                              const ArtworkTileRect& tile,
                              SDL_Texture* selectionFrame,
                              bool selected,
                              SDL_Color selectionColor) {
    if (!renderer || !selected) return;
    if (selectionFrame) {
        const SDL_Rect frame{tile.x - 10, tile.y - 10,
                             tile.width + 20, tile.height + 20};
        SDL_RenderCopy(renderer, selectionFrame, nullptr, &frame);
        return;
    }

    SDL_SetRenderDrawColor(renderer, selectionColor.r, selectionColor.g,
        selectionColor.b, selectionColor.a);
    const SDL_Rect frame{tile.x - 4, tile.y - 4,
                         tile.width + 8, tile.height + 8};
    SDL_RenderDrawRect(renderer, &frame);
}

void drawArtworkTileCategoryIcon(SDL_Renderer* renderer,
                                 const ArtworkTileRect& tile,
                                 SDL_Texture* categoryIcon,
                                 SDL_Color badgeColor) {
    if (!renderer || !categoryIcon) return;
    const auto badge = toSDLRect(artworkCategoryBadgeRect(tile));
    drawRoundedBadge(renderer, badge, 17, badgeColor);
    const auto icon = toSDLRect(artworkCategoryIconRect(tile));
    SDL_RenderCopy(renderer, categoryIcon, nullptr, &icon);
}

void drawArtworkTilePlatformIcon(SDL_Renderer* renderer,
                                 const ArtworkTileRect& tile,
                                 SDL_Texture* platformIconSheet,
                                 int platformIconIndex,
                                 SDL_Color badgeColor) {
    if (!renderer || !platformIconSheet || platformIconIndex < 0 ||
        platformIconIndex >= 10)
        return;
    const auto badge = toSDLRect(artworkPlatformBadgeRect(tile));
    drawRoundedBadge(renderer, badge, 17, badgeColor);
    const auto destination = toSDLRect(artworkPlatformIconRect(tile));
    const auto source = toSDLRect(
        artworkPlatformIconSourceRect(platformIconIndex));
    SDL_RenderCopy(renderer, platformIconSheet, &source, &destination);
}

void drawArtworkGrid(SDL_Renderer* renderer,
                     SDL_Texture* const artwork[4],
                     const ArtworkTileCaption captions[4],
                     int firstIndex, int itemCount, int selectedIndex,
                     SDL_Texture* selectionFrame,
                     int horizontalOffset,
                     SDL_Color tileColor,
                     SDL_Color captionPanelColor,
                     SDL_Color selectionColor,
                     SDL_Color cornerColor) {
    if (itemCount <= 0) return;
    for (int cell = 0; cell < kArtworkGridPageSize; ++cell) {
        const int index = firstIndex + cell;
        if (index < 0 || index >= itemCount) continue;
        ArtworkTileRect tile = artworkGridTileRect(cell);
        tile.x += horizontalOffset;
        drawArtworkTileSurface(renderer, tile, artwork[cell],
                               cornerColor, tileColor);
        if (captions)
            drawArtworkTileCaption(renderer, tile, captions[cell],
                                   captionPanelColor);
        drawArtworkTileSelection(renderer, tile, selectionFrame,
                                 index == selectedIndex, selectionColor);
    }
}

void drawArtworkGridCategoryIcons(SDL_Renderer* renderer,
                                  SDL_Texture* categoryIcon,
                                  int firstIndex, int itemCount,
                                  int horizontalOffset,
                                  SDL_Color badgeColor) {
    if (!renderer || !categoryIcon || itemCount <= 0) return;
    for (int cell = 0; cell < kArtworkGridPageSize; ++cell) {
        const int index = firstIndex + cell;
        if (index < 0 || index >= itemCount) continue;
        ArtworkTileRect tile = artworkGridTileRect(cell);
        tile.x += horizontalOffset;
        drawArtworkTileCategoryIcon(renderer, tile, categoryIcon,
                                    badgeColor);
    }
}

} // namespace KiddosUI
