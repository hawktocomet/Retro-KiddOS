// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../ui/ArtworkGridLayout.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "MusicTransportLayout.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace {

void drawFittedText(SDL_Renderer* renderer, const Text& text,
                    int centerX, int y, int maximumWidth) {
    if (!renderer || !text.texture || text.w <= 0 || text.h <= 0)
        return;
    const float scale = text.w > maximumWidth
        ? static_cast<float>(maximumWidth) / text.w : 1.0f;
    const int width = std::max(1, static_cast<int>(text.w * scale));
    const int height = std::max(1, static_cast<int>(text.h * scale));
    const SDL_Rect destination{centerX - width / 2, y, width, height};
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
        static_cast<int>(tracks.size()), "B NOW PLAYING");
    KiddosUI::drawArtworkGrid(r, ui.musicImages, captions, first,
        static_cast<int>(tracks.size()),
        ui.mediaBrowser->musicTracks.selectedRow, ui.homeSelectionFrame,
        slide, ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    const int playing = ui.musicCurrentTrackIndex;
    if (playing >= first && playing < first + 4) {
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
    drawFittedText(r, ui.musicNowPlayingTitle, 360, 531, 632);
    drawFittedText(r, ui.musicNowPlayingArtist, 360, 567, 600);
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
        KiddosUI::MusicTransportLayout::transportCentersX;
    constexpr int controlY = KiddosUI::MusicTransportLayout::centerY;
    drawText(r, ui.musicShuffleEnabled ? ui.musicShuffleOn
                                       : ui.musicShuffleOff,
             KiddosUI::MusicTransportLayout::shuffleCenterX,
             KiddosUI::MusicTransportLayout::optionY);
    drawText(r, ui.musicRepeatEnabled ? ui.musicRepeatOn
                                      : ui.musicRepeatOff,
             KiddosUI::MusicTransportLayout::repeatCenterX,
             KiddosUI::MusicTransportLayout::optionY);

    const int buttonHalf = KiddosUI::MusicTransportLayout::buttonSize / 2;
    for (const int center : {centers[0], centers[1], centers[2]}) {
        const SDL_Rect button{center - buttonHalf, controlY - buttonHalf,
                              buttonHalf * 2, buttonHalf * 2};
        const SDL_Color fill = center == centers[1]
            ? accent : ui.palette.panel;
        KiddosUI::drawArtworkRoundedFill(r, button, fill, buttonHalf);
    }

    const SDL_Color skipColor = ui.palette.text;
    SDL_SetRenderDrawColor(r, skipColor.r, skipColor.g,
                           skipColor.b, skipColor.a);
    const SDL_Rect previousBar{centers[0] - 11, controlY - 12, 4, 24};
    SDL_RenderFillRect(r, &previousBar);
    drawTransportTriangle(r, centers[0] + 3, controlY, false, skipColor);

    const SDL_Color centerColor = ui.palette.background;
    if (paused) {
        drawTransportTriangle(r, centers[1], controlY, true, centerColor);
    } else {
        SDL_Rect pauseBarA{centers[1] - 9, controlY - 12, 6, 24};
        SDL_Rect pauseBarB{centers[1] + 3, controlY - 12, 6, 24};
        SDL_SetRenderDrawColor(r, centerColor.r, centerColor.g,
                               centerColor.b, centerColor.a);
        SDL_RenderFillRect(r, &pauseBarA);
        SDL_RenderFillRect(r, &pauseBarB);
    }
    drawTransportTriangle(r, centers[2] - 3, controlY, true, skipColor);
    const SDL_Rect nextBar{centers[2] + 7, controlY - 12, 4, 24};
    SDL_SetRenderDrawColor(r, skipColor.r, skipColor.g,
                           skipColor.b, skipColor.a);
    SDL_RenderFillRect(r, &nextBar);

    drawText(r, ui.musicNowPlayingFooter, 360,
             KiddosUI::MusicTransportLayout::footerY);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
