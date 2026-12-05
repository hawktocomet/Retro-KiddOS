// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include <algorithm>
#include <string>

void drawMusic(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 68);
    drawText(r, ui.musicSubtitle, 360, 119);
    drawBattery(ui);

    const SDL_Rect tiles[4] = {
        {88, 174, 252, 190}, {380, 174, 252, 190},
        {88, 396, 252, 190}, {380, 396, 252, 190}
    };

    const auto& playlists = KiddosServices::musicPlaylists();
    const int pageStart = ui.mediaBrowser->music.scrollOffset;

    for (int i = 0; i < 4; ++i) {
        const int itemIndex = pageStart + i;
        const bool occupied = itemIndex < static_cast<int>(playlists.size()) &&
            !playlists[static_cast<std::size_t>(itemIndex)].tracks.empty();
        if (!occupied)
            continue;

        const SDL_Rect tile = tiles[i];
        SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
        SDL_RenderFillRect(r, &tile);

        if (ui.musicImages[i]) {
            int iw = 0, ih = 0;
            if (SDL_QueryTexture(ui.musicImages[i], nullptr, nullptr,
                                 &iw, &ih) == 0 && iw > 0 && ih > 0) {
                const float scale = std::min(232.0f / iw, 174.0f / ih);
                const int imageWidth = static_cast<int>(iw * scale);
                const int imageHeight = static_cast<int>(ih * scale);
                SDL_Rect image = {
                    tile.x + (tile.w - imageWidth) / 2,
                    tile.y + (tile.h - imageHeight) / 2,
                    imageWidth, imageHeight
                };
                SDL_RenderCopy(r, ui.musicImages[i], nullptr, &image);
            }
        }

        if (itemIndex == ui.mediaBrowser->music.selectedRow) {
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            for (int n = 0; n < 5; ++n) {
                SDL_Rect outline = {
                    tile.x - n, tile.y - n,
                    tile.w + n * 2, tile.h + n * 2
                };
                SDL_RenderDrawRect(r, &outline);
            }
        }
    }

    drawText(r, ui.musicFooter, 360, 625);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawMusicPlaylist(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 68);
    drawText(r, ui.musicSubtitle, 360, 119);
    drawBattery(ui);

    const auto& playlists = KiddosServices::musicPlaylists();
    const int playlistIndex = ui.mediaBrowser->musicPlaylistIndex;
    const std::vector<MusicTrack> emptyTracks;
    const auto& tracks = playlistIndex >= 0 &&
        playlistIndex < static_cast<int>(playlists.size())
        ? playlists[static_cast<std::size_t>(playlistIndex)].tracks
        : emptyTracks;
    const int first = std::max(0, ui.mediaBrowser->musicTracks.scrollOffset);
    constexpr int visibleRows = 8;
    const SDL_Color white = {245, 248, 255, 255};
    const SDL_Color muted = {155, 177, 215, 255};

    for (int row = 0; row < visibleRows; ++row) {
        const int index = first + row;
        if (index >= static_cast<int>(tracks.size())) break;
        SDL_Rect item = {76, 158 + row * 54, 568, 46};
        if (index == ui.mediaBrowser->musicTracks.selectedRow) {
            SDL_SetRenderDrawColor(r, 35, 91, 139, 255);
            SDL_RenderFillRect(r, &item);
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            SDL_RenderDrawRect(r, &item);
        }
        drawTextAt(r, ui.labelFont,
                     tracks[static_cast<std::size_t>(index)].title,
                     94, item.y + 10,
                     index == ui.mediaBrowser->musicTracks.selectedRow ? white : muted);
    }

    drawText(r, ui.musicFooter, 360, 625);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawNowPlaying(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawText(r, ui.heading, 360, 68);
    drawBattery(ui);

    const SDL_Rect artwork = {215, 112, 290, 290};

    if (ui.musicArtwork) {
        SDL_RenderCopy(r, ui.musicArtwork, nullptr, &artwork);
    } else {
        SDL_Rect fallback = artwork;
        SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
        SDL_RenderFillRect(r, &fallback);
        SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
        SDL_Rect stem = {340, 174, 12, 138};
        SDL_RenderFillRect(r, &stem);
        SDL_Rect flag = {350, 174, 62, 12};
        SDL_RenderFillRect(r, &flag);
        SDL_Rect note = {300, 288, 48, 30};
        SDL_RenderFillRect(r, &note);
        SDL_Rect note2 = {350, 288, 48, 30};
        SDL_RenderFillRect(r, &note2);
    }

    const bool paused = KiddosServices::musicPaused();
    drawText(r, paused ? ui.musicNowPlayingPaused
                       : ui.musicNowPlayingPlaying, 360, 420);
    drawText(r, ui.musicNowPlayingPlaylist, 360, 455);
    drawText(r, ui.musicNowPlayingTitle, 360, 484);
    drawText(r, ui.musicNowPlayingArtist, 360, 509);

    SDL_Rect progressBackground{90, 540, 540, 12};
    SDL_SetRenderDrawColor(r, 38, 51, 82, 255);
    SDL_RenderFillRect(r, &progressBackground);
    if (ui.musicProgressKnown) {
        SDL_Rect progressFill = progressBackground;
        progressFill.w = static_cast<int>(540.0 * ui.musicProgress);
        if (progressFill.w > 0) {
            SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
            SDL_RenderFillRect(r, &progressFill);
        }
    }
    drawText(r, ui.musicNowPlayingTimes, 360, 559);

    // Previous, play/pause, and next controls use simple geometry so the
    // player redraws without making textures or surfaces per frame.
    SDL_SetRenderDrawColor(r, 155, 177, 215, 255);
    SDL_Rect previousBar{264, 595, 6, 30};
    SDL_RenderFillRect(r, &previousBar);
    SDL_Point previousTriangle[3] = {{258, 595}, {258, 625}, {238, 610}};
    SDL_RenderDrawLines(r, previousTriangle, 3);
    SDL_RenderDrawLine(r, previousTriangle[2].x, previousTriangle[2].y,
                       previousTriangle[0].x, previousTriangle[0].y);

    SDL_SetRenderDrawColor(r, 80, 190, 255, 255);
    if (paused) {
        SDL_Point playTriangle[3] = {{352, 593}, {352, 627}, {382, 610}};
        SDL_RenderDrawLines(r, playTriangle, 3);
        SDL_RenderDrawLine(r, playTriangle[2].x, playTriangle[2].y,
                           playTriangle[0].x, playTriangle[0].y);
    } else {
        SDL_Rect pauseBars[2] = {{350, 595, 9, 30}, {370, 595, 9, 30}};
        SDL_RenderFillRects(r, pauseBars, 2);
    }

    SDL_SetRenderDrawColor(r, 155, 177, 215, 255);
    SDL_Point nextTriangle[3] = {{444, 595}, {444, 625}, {464, 610}};
    SDL_RenderDrawLines(r, nextTriangle, 3);
    SDL_RenderDrawLine(r, nextTriangle[2].x, nextTriangle[2].y,
                       nextTriangle[0].x, nextTriangle[0].y);
    SDL_Rect nextBar{466, 595, 6, 30};
    SDL_RenderFillRect(r, &nextBar);

    drawText(r, ui.musicNowPlayingCount, 360, 633);
    drawText(r, ui.musicNowPlayingFooter, 360, 656);
    drawText(r, ui.musicNowPlayingFooter2, 360, 678);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
