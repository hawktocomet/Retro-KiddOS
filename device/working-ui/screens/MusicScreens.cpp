// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../ui/ArtworkGridLayout.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "MusicTransportLayout.hpp"
#include "MusicTextLayout.hpp"
#include "MusicTrackPageLayout.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace {

void drawFittedText(SDL_Renderer* renderer, const Text& text,
                    KiddosUI::TextRegion region) {
    if (!renderer || !text.texture || text.w <= 0 || text.h <= 0)
        return;
    const auto fitted = KiddosUI::fitTextToRegion(text.w, text.h, region);
    if (fitted.width <= 0 || fitted.height <= 0) return;
    const SDL_Rect destination{fitted.x, fitted.y,
                              fitted.width, fitted.height};
    SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
}

void drawTransportTriangle(SDL_Renderer* renderer, int centerX, int centerY,
                           bool pointsRight, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    constexpr int halfHeight = 12;
    constexpr int width = 20;
    for (int y = -halfHeight; y <= halfHeight; ++y) {
        const int extent = width * (halfHeight - std::abs(y)) / halfHeight;
        if (pointsRight)
            SDL_RenderDrawLine(renderer, centerX - width / 2, centerY + y,
                               centerX - width / 2 + extent, centerY + y);
        else
            SDL_RenderDrawLine(renderer, centerX + width / 2 - extent,
                               centerY + y, centerX + width / 2,
                               centerY + y);
    }
}

void drawCircle(SDL_Renderer* renderer, int centerX, int centerY,
                int radius, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int y = -radius; y <= radius; ++y) {
        const int halfWidth = static_cast<int>(std::sqrt(
            radius * radius - y * y));
        SDL_RenderDrawLine(renderer, centerX - halfWidth, centerY + y,
                           centerX + halfWidth, centerY + y);
    }
}

void drawTextAt(SDL_Renderer* renderer, const Text& text, int x, int y) {
    if (!renderer || !text.texture || text.w <= 0 || text.h <= 0) return;
    const SDL_Rect destination{x, y, text.w, text.h};
    SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
}

void setDrawColor(SDL_Renderer* renderer, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g,
                           color.b, color.a);
}

void drawControlCircle(SDL_Renderer* renderer, int centerX, int centerY,
                       int size, SDL_Color fill) {
    const int radius = size / 2;
    KiddosUI::drawArtworkRoundedFill(
        renderer, {centerX - radius, centerY - radius, size, size},
        fill, radius);
}

void drawPreviousIcon(SDL_Renderer* renderer, int centerX, int centerY,
                      SDL_Color color) {
    setDrawColor(renderer, color);
    const SDL_Rect bar{centerX - 10, centerY - 11, 4, 22};
    SDL_RenderFillRect(renderer, &bar);
    drawTransportTriangle(renderer, centerX + 3, centerY, false, color);
}

void drawNextIcon(SDL_Renderer* renderer, int centerX, int centerY,
                  SDL_Color color) {
    drawTransportTriangle(renderer, centerX - 3, centerY, true, color);
    setDrawColor(renderer, color);
    const SDL_Rect bar{centerX + 7, centerY - 11, 4, 22};
    SDL_RenderFillRect(renderer, &bar);
}

void drawShuffleIcon(SDL_Renderer* renderer, int centerX, int centerY,
                     SDL_Color color) {
    setDrawColor(renderer, color);
    SDL_RenderDrawLine(renderer, centerX - 12, centerY - 10,
                       centerX + 11, centerY + 10);
    SDL_RenderDrawLine(renderer, centerX - 12, centerY + 10,
                       centerX - 3, centerY + 2);
    SDL_RenderDrawLine(renderer, centerX + 2, centerY - 2,
                       centerX + 11, centerY - 10);
    drawTransportTriangle(renderer, centerX + 8, centerY - 10,
                          true, color);
    drawTransportTriangle(renderer, centerX + 8, centerY + 10,
                          true, color);
}

void drawRepeatIcon(SDL_Renderer* renderer, int centerX, int centerY,
                    SDL_Color color) {
    setDrawColor(renderer, color);
    SDL_RenderDrawLine(renderer, centerX - 9, centerY - 8,
                       centerX + 7, centerY - 8);
    SDL_RenderDrawLine(renderer, centerX + 9, centerY - 6,
                       centerX + 9, centerY + 6);
    SDL_RenderDrawLine(renderer, centerX + 7, centerY + 8,
                       centerX - 7, centerY + 8);
    SDL_RenderDrawLine(renderer, centerX - 9, centerY + 6,
                       centerX - 9, centerY - 5);
    drawTransportTriangle(renderer, centerX + 10, centerY - 8,
                          true, color);
    drawTransportTriangle(renderer, centerX - 10, centerY + 8,
                          false, color);
}

void drawTrackGridIcon(SDL_Renderer* renderer, int centerX, int centerY,
                       SDL_Color color) {
    setDrawColor(renderer, color);
    constexpr int tileSize = 7;
    constexpr int gap = 4;
    for (int row = 0; row < 2; ++row) {
        for (int column = 0; column < 2; ++column) {
            const SDL_Rect tile{
                centerX - tileSize - gap / 2 + column * (tileSize + gap),
                centerY - tileSize - gap / 2 + row * (tileSize + gap),
                tileSize, tileSize
            };
            SDL_RenderFillRect(renderer, &tile);
        }
    }
}

void drawMusicButtonGlyph(UI& ui, int index, int centerX,
                          bool active = false) {
    SDL_Renderer* renderer = ui.renderer;
    const int width = index == 5 ? 48 : 28;
    const int y = KiddosUI::MusicTransportLayout::glyphY;
    const SDL_Color fill = active ? ui.palette.accent : ui.palette.panel;
    KiddosUI::drawArtworkRoundedFill(
        renderer, {centerX - width / 2, y, width,
                   KiddosUI::MusicTransportLayout::glyphHeight},
        fill, KiddosUI::MusicTransportLayout::glyphHeight / 2);
    const Text& glyph = ui.musicButtonGlyphs[index];
    if (glyph.texture && glyph.w > 0 && glyph.h > 0) {
        const SDL_Color text = active
            ? ui.palette.background : ui.palette.text;
        SDL_SetTextureColorMod(glyph.texture,
                               text.r, text.g, text.b);
        const auto fitted = KiddosUI::fitTextToRegion(
            glyph.w, glyph.h,
            {centerX - width / 2 + 2, y + 1, width - 4,
             KiddosUI::MusicTransportLayout::glyphHeight - 2});
        const SDL_Rect destination{fitted.x, fitted.y,
                                   fitted.width, fitted.height};
        SDL_RenderCopy(renderer, glyph.texture, nullptr, &destination);
    }
}

} // namespace

void drawMusic(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    const auto& playlists = KiddosServices::musicPlaylists();
    const int pageStart = ui.mediaBrowser->music.scrollOffset;
    const int slide = artworkPageOffset(ui);
    drawHomeCollectionHeader(ui);
    KiddosUI::drawArtworkGrid(r, ui.musicImages, nullptr, pageStart,
        static_cast<int>(playlists.size()),
        ui.mediaBrowser->music.selectedRow, ui.homeSelectionFrame, slide,
        ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    KiddosUI::drawArtworkGridCategoryIcons(r, ui.homeIcons[2], pageStart,
        static_cast<int>(playlists.size()), slide,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 220});
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawMusicPlaylist(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    const auto& playlists = KiddosServices::musicPlaylists();
    const int playlistIndex = ui.mediaBrowser->musicPlaylistIndex;
    const std::vector<MusicTrack> emptyTracks;
    const auto& tracks = playlistIndex >= 0 &&
        playlistIndex < static_cast<int>(playlists.size())
        ? playlists[static_cast<std::size_t>(playlistIndex)].tracks
        : emptyTracks;
    const int first = std::max(0, ui.mediaBrowser->musicTracks.scrollOffset);
    const int slide = artworkPageOffset(ui);
    KiddosUI::ArtworkTileCaption captions[4]{};
    for (int i = 0; i < 4; ++i)
        captions[i] = {ui.musicLabels[i].texture,
                       ui.musicLabels[i].w, ui.musicLabels[i].h};
    drawCollectionHeader(ui, "TRACK SELECTION", first,
        static_cast<int>(tracks.size()), "");
    const SDL_Rect backBadge{588, 57, 28, 28};
    KiddosUI::drawArtworkRoundedFill(r, backBadge, ui.palette.panel, 14);
    drawText(r, ui.musicButtonGlyphs[6], 602,
             57 + (28 - ui.musicButtonGlyphs[6].h) / 2);
    setDrawColor(r, ui.palette.muted);
    SDL_RenderDrawLine(r, 623, 71, 641, 71);
    SDL_RenderDrawLine(r, 623, 71, 630, 64);
    SDL_RenderDrawLine(r, 623, 71, 630, 78);
    KiddosUI::drawArtworkGrid(r, ui.musicImages, captions, first,
        static_cast<int>(tracks.size()),
        ui.mediaBrowser->musicTracks.selectedRow, ui.homeSelectionFrame,
        slide, ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    const int playing = ui.musicCurrentTrackIndex;
    if (KiddosUI::musicTrackVisibleInPage(playing, first)) {
        const int cell = playing - first;
        auto tile = KiddosUI::artworkGridTileRect(cell);
        tile.x += slide;
        const SDL_Rect badge{tile.x + 14, tile.y + 14, 154, 34};
        KiddosUI::drawArtworkRoundedFill(
            r, badge, ui.palette.accent, 15);
        drawText(r, ui.musicTrackPlayingBadge,
                 badge.x + badge.w / 2,
                 badge.y + (badge.h - ui.musicTrackPlayingBadge.h) / 2);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawNowPlaying(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui, false);
    drawText(r, ui.musicNowPlayingSection, 360, 70);

    const SDL_Color accent = ui.palette.accent;
    const SDL_Rect artworkShadow{149, 99, 422, 422};
    const SDL_Rect artworkFrame{143, 91, 434, 434};
    const SDL_Rect artworkRect{151, 99, 418, 418};
    KiddosUI::drawArtworkRoundedFill(r, artworkShadow, ui.palette.panel, 30);
    KiddosUI::drawArtworkRoundedFill(r, artworkFrame, accent, 30);
    const KiddosUI::ArtworkTileRect roundedArtwork{
        artworkRect.x, artworkRect.y, artworkRect.w, artworkRect.h
    };
    KiddosUI::drawArtworkTileSurface(r, roundedArtwork, ui.musicArtwork,
                                     accent, ui.palette.panel);

    const bool paused = KiddosServices::musicPaused();
    drawFittedText(r, ui.musicNowPlayingTitle,
        {KiddosUI::MusicTransportLayout::titleX,
         KiddosUI::MusicTransportLayout::titleY,
         KiddosUI::MusicTransportLayout::titleWidth,
         KiddosUI::MusicTransportLayout::titleHeight});
    drawFittedText(r, ui.musicNowPlayingArtist,
        {KiddosUI::MusicTransportLayout::artistX,
         KiddosUI::MusicTransportLayout::artistY,
         KiddosUI::MusicTransportLayout::artistWidth,
         KiddosUI::MusicTransportLayout::artistHeight});
    drawText(r, ui.musicNowPlayingCount, 360,
             KiddosUI::MusicTransportLayout::countY);

    const SDL_Rect progressBackground{78,
        KiddosUI::MusicTransportLayout::progressY, 564,
        KiddosUI::MusicTransportLayout::progressHeight};
    KiddosUI::drawArtworkRoundedFill(r, progressBackground,
                                     ui.palette.panel, 4);
    if (ui.musicProgressKnown) {
        const int fillWidth = static_cast<int>(progressBackground.w *
                                               ui.musicProgress);
        if (fillWidth > 0) {
            const SDL_Rect progressFill{progressBackground.x,
                progressBackground.y, fillWidth,
                progressBackground.h};
            KiddosUI::drawArtworkRoundedFill(r, progressFill, accent, 4);
            drawCircle(r, progressBackground.x + fillWidth,
                       progressBackground.y + progressBackground.h / 2,
                       6, ui.palette.text);
        }
    }
    drawTextAt(r, ui.musicNowPlayingElapsed,
               progressBackground.x,
               KiddosUI::MusicTransportLayout::elapsedY);
    drawTextAt(r, ui.musicNowPlayingDuration,
               progressBackground.x + progressBackground.w -
                   ui.musicNowPlayingDuration.w,
               KiddosUI::MusicTransportLayout::elapsedY);

    constexpr auto centers =
        KiddosUI::MusicTransportLayout::controlCentersX;
    constexpr int controlY = KiddosUI::MusicTransportLayout::centerY;
    const int buttonSize = KiddosUI::MusicTransportLayout::buttonSize;
    for (int index = 0; index < static_cast<int>(centers.size()); ++index) {
        const bool primary = index == 2;
        const bool activeToggle = (index == 0 && ui.musicShuffleEnabled) ||
                                  (index == 4 && ui.musicRepeatEnabled);
        const SDL_Color fill = primary || activeToggle
            ? accent : ui.palette.panel;
        drawControlCircle(r, centers[index], controlY, buttonSize, fill);
        const SDL_Color icon = primary || activeToggle
            ? ui.palette.background
            : ((index == 0 || index == 4) ? ui.palette.muted
                                          : ui.palette.text);
        switch (index) {
            case 0: drawShuffleIcon(r, centers[index], controlY, icon); break;
            case 1: drawPreviousIcon(r, centers[index], controlY, icon); break;
            case 2:
                if (paused) {
                    drawTransportTriangle(r, centers[index], controlY,
                                          true, icon);
                } else {
                    setDrawColor(r, icon);
                    const SDL_Rect pauseA{centers[index] - 8,
                                          controlY - 11, 6, 22};
                    const SDL_Rect pauseB{centers[index] + 2,
                                          controlY - 11, 6, 22};
                    SDL_RenderFillRect(r, &pauseA);
                    SDL_RenderFillRect(r, &pauseB);
                }
                break;
            case 3: drawNextIcon(r, centers[index], controlY, icon); break;
            case 4: drawRepeatIcon(r, centers[index], controlY, icon); break;
            case 5: drawTrackGridIcon(r, centers[index], controlY, icon); break;
        }
        drawMusicButtonGlyph(ui, index, centers[index], activeToggle);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
