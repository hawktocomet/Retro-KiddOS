// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../ui/ArtworkGridLayout.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "MusicTransportLayout.hpp"
#include "MusicTrackListRenderer.hpp"
#include "MusicTransportIcons.hpp"
#include "MusicTextLayout.hpp"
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

void drawTrackListIcon(SDL_Renderer* renderer, int centerX, int centerY,
                       SDL_Color color) {
    setDrawColor(renderer, color);
    for (int row = -7; row <= 7; row += 7) {
        const SDL_Rect bullet{centerX - 9, centerY + row - 1, 3, 3};
        const SDL_Rect line{centerX - 3, centerY + row - 1, 12, 3};
        SDL_RenderFillRect(renderer, &bullet);
        SDL_RenderFillRect(renderer, &line);
    }
}

void drawMusicButtonGlyph(UI& ui, int index, int centerX,
                          bool active = false) {
    SDL_Renderer* renderer = ui.renderer;
    const int width = index == 4 ? 48 : 28;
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
    drawSharedHeader(ui, KiddosUI::HeaderContext::Music);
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
    const unsigned now = SDL_GetTicks();
    const float scroll = ui.musicTrackScroll.position(now);
    const int cacheStart = ui.musicTrackScroll.cacheStart(now);
    const int playing = ui.musicCurrentTrackIndex;
    if (ui.musicTrackCacheStart != cacheStart ||
        ui.musicTrackCachePlaylist != playlistIndex)
        refreshMusicTrackList(ui, playlistIndex, cacheStart, playing);

    const bool playbackActive = KiddosServices::musicPlaying() ||
        KiddosServices::musicPaused();
    drawSharedHeader(ui, playbackActive
        ? KiddosUI::HeaderContext::NowPlaying
        : KiddosUI::HeaderContext::MusicPlaylist);
    drawTextAt(r, ui.headingFont, "TRACK SELECTION", 42, 104,
               ui.palette.text);

    KiddosUI::MusicTrackListRow rows[KiddosUI::MusicTrackListLayout::cacheRows]{};
    for (int slot = 0; slot < KiddosUI::MusicTrackListLayout::cacheRows; ++slot) {
        rows[slot] = {ui.musicTrackListImages[slot],
            ui.musicTrackListTitles[slot], ui.musicTrackListArtists[slot],
            ui.musicTrackListNoArtwork[slot]};
    }
    KiddosUI::drawMusicTrackListRows(r, rows, cacheStart,
        static_cast<int>(tracks.size()),
        ui.mediaBrowser->musicTracks.selectedRow, playing, scroll, ui.palette);
    drawTextAt(r, ui.footerFont, playbackActive
        ? "UP/DOWN MOVE     A PLAY"
        : "UP/DOWN MOVE     A PLAY     B BACK", 203, 666,
        ui.palette.muted);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawNowPlaying(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawSharedHeader(ui, KiddosUI::HeaderContext::NowPlaying);
    drawText(r, ui.musicNowPlayingSection, 360, 97);

    const SDL_Color accent = ui.palette.accent;
    const SDL_Rect artworkShadow{167, 132, 386, 386};
    const SDL_Rect artworkFrame{161, 124, 398, 398};
    const SDL_Rect artworkRect{169, 132, 382, 382};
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
        const bool activeToggle = index == 0 && ui.musicShuffleEnabled;
        const SDL_Color fill = primary || activeToggle
            ? accent : ui.palette.panel;
        drawControlCircle(r, centers[index], controlY, buttonSize, fill);
        const SDL_Color icon = primary || activeToggle
            ? ui.palette.background
            : (index == 0 ? ui.palette.muted : ui.palette.text);
        switch (index) {
            case 0: KiddosUI::MusicTransportIcons::drawShuffle(
                        r, centers[index], controlY, icon); break;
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
            case 4: drawTrackListIcon(r, centers[index], controlY, icon); break;
        }
        drawMusicButtonGlyph(ui, index, centers[index], activeToggle);
    }
    if (ui.musicStoryMode) {
        Text seekHint = makeText(r, ui.footerFont,
            "D-PAD 15s BACK / FORWARD", ui.palette.muted);
        drawText(r, seekHint, 360,
                 KiddosUI::MusicTransportLayout::storySeekHintY);
        destroyText(seekHint);
    }
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
