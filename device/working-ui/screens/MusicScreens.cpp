// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "MusicTransportLayout.hpp"
#include <algorithm>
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
    for (int offset = 0; offset <= 15; ++offset) {
        const int halfHeight = 2 + offset;
        const int x = pointsRight ? centerX + 8 - offset
                                  : centerX - 8 + offset;
        SDL_RenderDrawLine(renderer, x, centerY - halfHeight,
                           x, centerY + halfHeight);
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
    drawCollectionHeader(ui, "TRACKS", first,
        static_cast<int>(tracks.size()), "B NOW PLAYING");
    KiddosUI::drawArtworkGrid(r, ui.musicImages, captions, first,
        static_cast<int>(tracks.size()),
        ui.mediaBrowser->musicTracks.selectedRow, ui.homeSelectionFrame,
        slide, ui.palette.panel,
        {ui.palette.background.r, ui.palette.background.g,
         ui.palette.background.b, 224},
        ui.palette.accent, ui.palette.background);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawNowPlaying(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(ui);
    drawKiddosHeader(ui, false);
    drawText(r, ui.musicNowPlayingSection, 360, 72);

    const SDL_Color accent = ui.palette.accent;
    const SDL_Rect artworkFrame{158, 90, 404, 404};
    const SDL_Rect artworkRect{167, 99, 386, 386};
    KiddosUI::drawArtworkRoundedFill(r, artworkFrame, accent, 28);
    const KiddosUI::ArtworkTileRect roundedArtwork{
        artworkRect.x, artworkRect.y, artworkRect.w, artworkRect.h
    };
    KiddosUI::drawArtworkTileSurface(r, roundedArtwork, ui.musicArtwork,
                                     accent, ui.palette.panel);

    const bool paused = KiddosServices::musicPaused();
    drawFittedText(r, ui.musicNowPlayingTitle, 360, 500, 640);
    drawFittedText(r, ui.musicNowPlayingArtist, 360, 545, 620);
    drawText(r, ui.musicNowPlayingCount, 360, 566);

    SDL_Rect progressBackground{100, 592, 520, 5};
    SDL_SetRenderDrawColor(r, ui.palette.panel.r, ui.palette.panel.g, ui.palette.panel.b, 255);
    SDL_RenderFillRect(r, &progressBackground);
    if (ui.musicProgressKnown) {
        SDL_Rect progressFill = progressBackground;
        progressFill.w = static_cast<int>(520.0 * ui.musicProgress);
        if (progressFill.w > 0) {
            SDL_SetRenderDrawColor(r, accent.r, accent.g, accent.b, 255);
            SDL_RenderFillRect(r, &progressFill);
        }
    }
    drawText(r, ui.musicNowPlayingTimes, 360, 603);

    const SDL_Color controlColor = ui.palette.text;
    constexpr auto centers = KiddosUI::MusicTransportLayout::centersX;
    constexpr int controlY = KiddosUI::MusicTransportLayout::centerY;
    drawText(r, ui.musicShuffleEnabled ? ui.musicShuffleOn
                                       : ui.musicShuffleOff, 166, 638);
    drawText(r, ui.musicRepeatEnabled ? ui.musicRepeatOn
                                      : ui.musicRepeatOff, 554, 638);
    drawTransportTriangle(r, centers[1], controlY, false, controlColor);
    SDL_SetRenderDrawColor(r, controlColor.r, controlColor.g,
                           controlColor.b, controlColor.a);
    SDL_Rect previousBar{centers[0] - 2, controlY - 11, 4, 22};
    SDL_RenderFillRect(r, &previousBar);
    if (paused) {
        drawTransportTriangle(r, centers[2], controlY, true, accent);
    } else {
        SDL_Rect pauseBarA{centers[2] - 9, controlY - 11, 6, 22};
        SDL_Rect pauseBarB{centers[2] + 3, controlY - 11, 6, 22};
        SDL_SetRenderDrawColor(r, accent.r, accent.g, accent.b, accent.a);
        SDL_RenderFillRect(r, &pauseBarA);
        SDL_RenderFillRect(r, &pauseBarB);
    }
    SDL_Rect nextBar{centers[4] - 2, controlY - 11, 4, 22};
    SDL_SetRenderDrawColor(r, controlColor.r, controlColor.g,
                           controlColor.b, controlColor.a);
    SDL_RenderFillRect(r, &nextBar);
    drawTransportTriangle(r, centers[3], controlY, true, controlColor);
    drawText(r, ui.musicNowPlayingFooter, 360, 685);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
