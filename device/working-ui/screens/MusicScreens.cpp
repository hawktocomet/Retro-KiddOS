// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../ui/UI.hpp"
#include "../ui/ArtworkGrid.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include <string>

void drawMusic(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    const auto& playlists = KiddosServices::musicPlaylists();
    const int pageStart = ui.mediaBrowser->music.scrollOffset;
    KiddosUI::ArtworkTileCaption captions[4]{};
    for (int i = 0; i < 4; ++i)
        captions[i] = {ui.musicLabels[i].texture,
                       ui.musicLabels[i].w, ui.musicLabels[i].h};
    drawCollectionHeader(ui, "MUSIC PLAYLISTS", pageStart,
                         static_cast<int>(playlists.size()));
    KiddosUI::drawArtworkGrid(r, ui.musicImages, captions, pageStart,
        static_cast<int>(playlists.size()),
        ui.mediaBrowser->music.selectedRow, ui.homeSelectionFrame);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}

void drawMusicPlaylist(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    const auto& playlists = KiddosServices::musicPlaylists();
    const int playlistIndex = ui.mediaBrowser->musicPlaylistIndex;
    const std::vector<MusicTrack> emptyTracks;
    const auto& tracks = playlistIndex >= 0 &&
        playlistIndex < static_cast<int>(playlists.size())
        ? playlists[static_cast<std::size_t>(playlistIndex)].tracks
        : emptyTracks;
    const int first = std::max(0, ui.mediaBrowser->musicTracks.scrollOffset);
    const std::string category = playlistIndex >= 0 &&
        playlistIndex < static_cast<int>(playlists.size())
        ? "TRACKS " + playlists[static_cast<std::size_t>(playlistIndex)].title
        : "TRACKS";
    KiddosUI::ArtworkTileCaption captions[4]{};
    for (int i = 0; i < 4; ++i)
        captions[i] = {ui.musicLabels[i].texture,
                       ui.musicLabels[i].w, ui.musicLabels[i].h};
    drawCollectionHeader(ui, category.c_str(), first,
        static_cast<int>(tracks.size()), "B NOW PLAYING", false);
    KiddosUI::drawArtworkGrid(r, ui.musicImages, captions, first,
        static_cast<int>(tracks.size()),
        ui.mediaBrowser->musicTracks.selectedRow, ui.homeSelectionFrame);
    drawText(r, ui.musicTrackSelectionFooter, 360, 671);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}


void drawNowPlaying(UI& ui) {
    SDL_Renderer* r = ui.renderer;
    drawSimplePanel(r);
    drawKiddosHeader(ui, false);
    drawText(r, ui.musicNowPlayingSection, 360, 72);

    const SDL_Rect artwork = {170, 92, 380, 380};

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
    SDL_SetRenderDrawColor(r, 155, 177, 215, 255);
    SDL_Rect previousBar{246, 479, 4, 18};
    SDL_RenderFillRect(r, &previousBar);
    const SDL_Point previousTriangle[3] = {{242, 478}, {242, 498}, {229, 488}};
    SDL_RenderDrawLines(r, previousTriangle, 3);
    SDL_RenderDrawLine(r, previousTriangle[2].x, previousTriangle[2].y,
                       previousTriangle[0].x, previousTriangle[0].y);
    const SDL_Point nextTriangle[3] = {{478, 478}, {478, 498}, {491, 488}};
    SDL_RenderDrawLines(r, nextTriangle, 3);
    SDL_RenderDrawLine(r, nextTriangle[2].x, nextTriangle[2].y,
                       nextTriangle[0].x, nextTriangle[0].y);
    SDL_Rect nextBar{491, 479, 4, 18};
    SDL_RenderFillRect(r, &nextBar);
    drawText(r, paused ? ui.musicNowPlayingPaused
                       : ui.musicNowPlayingPlaying, 360, 478);
    drawText(r, ui.musicNowPlayingTitle, 360, 508);
    drawText(r, ui.musicNowPlayingArtist, 360, 538);
    drawText(r, ui.musicNowPlayingPlaylist, 360, 560);

    SDL_Rect progressBackground{90, 582, 540, 8};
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
    drawText(r, ui.musicNowPlayingTimes, 360, 597);
    drawText(r, ui.musicNowPlayingCount, 360, 620);

    const SDL_Rect shufflePill{174, 638, 160, 28};
    const SDL_Rect repeatPill{386, 638, 160, 28};
    SDL_SetRenderDrawColor(r, 28, 38, 68, 255);
    SDL_RenderFillRect(r, &shufflePill);
    SDL_RenderFillRect(r, &repeatPill);
    SDL_SetRenderDrawColor(r, ui.musicShuffleEnabled ? 80 : 62,
        ui.musicShuffleEnabled ? 190 : 77,
        ui.musicShuffleEnabled ? 255 : 104, 255);
    SDL_RenderDrawRect(r, &shufflePill);
    SDL_SetRenderDrawColor(r, ui.musicRepeatEnabled ? 80 : 62,
        ui.musicRepeatEnabled ? 190 : 77,
        ui.musicRepeatEnabled ? 255 : 104, 255);
    SDL_RenderDrawRect(r, &repeatPill);
    drawText(r, ui.musicShuffleEnabled ? ui.musicShuffleOn
                                       : ui.musicShuffleOff, 254, 644);
    drawText(r, ui.musicRepeatEnabled ? ui.musicRepeatOn
                                      : ui.musicRepeatOff, 466, 644);
    drawText(r, ui.musicNowPlayingFooter, 360, 676);
    drawText(r, ui.musicNowPlayingFooter2, 360, 697);
    drawHardwareNotice(ui);
    SDL_RenderPresent(r);
}
