// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "MusicTrackListLayout.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../ui/ThemePalette.hpp"
#include "../ui/UI.hpp"

#include <SDL.h>
#include <algorithm>
#include <cmath>

namespace KiddosUI {

struct MusicTrackListRow {
    SDL_Texture* artwork = nullptr;
    Text title;
    Text artist;
    Text noArtwork;
};

inline void drawMusicTrackListTriangle(SDL_Renderer* renderer, int cx, int cy,
                                       SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int y = -8; y <= 8; ++y) {
        const int extent = 13 * (8 - std::abs(y)) / 8;
        SDL_RenderDrawLine(renderer, cx - 5, cy + y,
                           cx - 5 + extent, cy + y);
    }
}

inline void drawMusicTrackListRows(SDL_Renderer* renderer,
    const MusicTrackListRow* rows, int firstIndex, int trackCount,
    int selectedIndex, int playingIndex, float scroll,
    const KiddosThemePalette& palette) {
    const SDL_Rect viewport{24, MusicTrackListLayout::viewportTop, 672,
        MusicTrackListLayout::viewportBottom - MusicTrackListLayout::viewportTop};
    SDL_RenderSetClipRect(renderer, &viewport);
    for (int slot = 0; slot < MusicTrackListLayout::cacheRows; ++slot) {
        const int itemIndex = firstIndex + slot;
        if (itemIndex < 0 || itemIndex >= trackCount) continue;
        const float itemY = MusicTrackListLayout::rowTop +
            (itemIndex - scroll) * MusicTrackListLayout::rowStep;
        const int y = static_cast<int>(std::lround(itemY));
        if (y + MusicTrackListLayout::rowHeight < viewport.y ||
            y > viewport.y + viewport.h) continue;

        const bool selected = itemIndex == selectedIndex;
        const SDL_Rect row{32, y, 656, MusicTrackListLayout::rowHeight};
        drawArtworkRoundedFill(renderer, row,
            selected ? palette.selection : palette.panel, 12);

        const SDL_Rect thumb{46, y + 6, MusicTrackListLayout::thumbnailSize,
                            MusicTrackListLayout::thumbnailSize};
        SDL_SetRenderDrawColor(renderer, palette.background.r,
            palette.background.g, palette.background.b, 255);
        SDL_RenderFillRect(renderer, &thumb);
        const auto& visual = rows[slot];
        if (visual.artwork) {
            int width = 0, height = 0;
            if (SDL_QueryTexture(visual.artwork, nullptr, nullptr,
                                 &width, &height) == 0 && width > 0 && height > 0) {
                const float scale = std::min(
                    static_cast<float>(thumb.w) / width,
                    static_cast<float>(thumb.h) / height);
                const int w = static_cast<int>(width * scale);
                const int h = static_cast<int>(height * scale);
                const SDL_Rect destination{thumb.x + (thumb.w - w) / 2,
                    thumb.y + (thumb.h - h) / 2, w, h};
                SDL_RenderCopy(renderer, visual.artwork, nullptr, &destination);
            }
        } else if (visual.noArtwork.texture) {
            const float scale = std::min(1.0f,
                static_cast<float>(thumb.w - 8) / visual.noArtwork.w);
            const int w = static_cast<int>(visual.noArtwork.w * scale);
            const int h = static_cast<int>(visual.noArtwork.h * scale);
            const SDL_Rect destination{thumb.x + (thumb.w - w) / 2,
                thumb.y + (thumb.h - h) / 2, w, h};
            SDL_RenderCopy(renderer, visual.noArtwork.texture,
                           nullptr, &destination);
        }
        auto copyText = [&](const Text& text, int x, int baseline) {
            if (!text.texture || text.w <= 0 || text.h <= 0) return;
            const SDL_Rect destination{x, baseline, text.w, text.h};
            SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
        };
        copyText(visual.title, 128, y + 12);
        copyText(visual.artist, 128, y + 46);

        if (itemIndex == playingIndex) {
            const int cx = 650, cy = y + 39;
            drawArtworkRoundedFill(renderer, {cx - 17, cy - 17, 34, 34},
                                   palette.accent, 17);
            drawMusicTrackListTriangle(renderer, cx, cy, palette.background);
        }
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

} // namespace KiddosUI
