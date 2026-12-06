// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/MusicBrowserController.hpp"
#include "../screens/MusicTrackPageLayout.hpp"

#include <iostream>
#include <vector>

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* message) {
        std::cout << (ok ? "PASS: " : "FAIL: ") << message << '\n';
        if (!ok)
            ++failures;
    };

    KiddosApp::MusicBrowserController controller;
    KiddosScreens::MediaBrowserState state;
    std::vector<::KiddosMusicPlaylist> playlists(5);
    playlists[1].tracks.resize(3);
    playlists[3].tracks.resize(20);
    playlists[4].tracks.resize(5);

    controller.movePlaylistSelection(state, playlists, 2);
    check(state.music.selectedRow == 1,
          "initial selection skips empty first playlist");

    controller.movePlaylistSelection(state, playlists, 2);
    check(state.music.selectedRow == 3,
          "down movement selects the occupied lower slot");

    controller.movePlaylistSelection(state, playlists, -1);
    check(state.music.selectedRow == 1,
          "left movement reaches the nearest remaining occupied slot");

    controller.movePlaylistSelection(state, playlists, 1);
    check(state.music.selectedRow == 1,
          "right movement clamps at the physical grid edge");

    controller.movePlaylistSelection(state, playlists, -2);
    check(state.music.selectedRow == 1,
          "up movement returns to the occupied upper slot");

    state.music.selectedRow = 3;
    check(controller.openSelectedPlaylist(state, playlists),
          "open populated playlist");
    check(state.musicPlaylistIndex == 3 && state.musicTracks.selectedRow == 0,
          "new playlist resets track selection");

    state.musicTracks.selectedRow = 12;
    state.musicTracks.scrollOffset = 12;
    check(controller.openSelectedPlaylist(state, playlists),
          "reopen same playlist");
    check(state.musicTracks.selectedRow == 12 &&
              state.musicTracks.scrollOffset == 12,
          "same playlist preserves the selected four-item page");

    state.music.selectedRow = 1;
    check(controller.openSelectedPlaylist(state, playlists),
          "switch playlist");
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "switching playlist resets track selection");

    state.musicTracks.selectedRow = 19;
    state.musicTracks.scrollOffset = 16;
    check(controller.openSelectedPlaylist(state, playlists),
          "reopen shorter playlist");
    check(state.musicTracks.selectedRow == 2 &&
              state.musicTracks.scrollOffset == 0,
          "shorter playlist clamps selection and scroll");

    state.music.selectedRow = 4;
    check(controller.openSelectedPlaylist(state, playlists),
          "five-track test playlist opens");
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "new five-track playlist opens on its first page");
    controller.moveTrackSelection(state, playlists, 1);
    controller.moveTrackSelection(state, playlists, 2);
    check(state.musicTracks.selectedRow == 3,
          "five-track grid navigates through the fourth item");
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 4 &&
              state.musicTracks.scrollOffset == 4,
          "fifth item opens the incomplete final artwork page");
    check(KiddosUI::musicTrackVisibleInPage(
              state.musicTracks.selectedRow, state.musicTracks.scrollOffset),
          "selection and current-track badge remain visible on final page");
    check(!KiddosUI::musicTrackVisibleInPage(0,
              state.musicTracks.scrollOffset),
          "earlier current track is not drawn on the final page");
    controller.moveTrackSelection(state, playlists, -1);
    check(state.musicTracks.selectedRow == 1 &&
              state.musicTracks.scrollOffset == 0,
          "left navigation returns from fifth track to earlier page");
    controller.moveTrackSelection(state, playlists, 2);
    check(state.musicTracks.selectedRow == 3,
          "return page navigation can select the fourth item");

    state.music.selectedRow = 0;
    check(!controller.openSelectedPlaylist(state, playlists),
          "empty playlist rejected");
    state.music.selectedRow = 99;
    check(!controller.openSelectedPlaylist(state, playlists),
          "invalid playlist index rejected");

    state.musicPlaylistIndex = 3;
    state.musicTracks.selectedRow = 0;
    state.musicTracks.scrollOffset = 0;
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 1 &&
              state.musicTracks.scrollOffset == 0,
          "right selects the neighbor within the artwork grid page");
    controller.moveTrackSelection(state, playlists, 2);
    check(state.musicTracks.selectedRow == 3,
          "down preserves the column in the artwork grid");
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 6 &&
              state.musicTracks.scrollOffset == 4,
          "right at the edge advances a page while preserving its row");
    controller.moveTrackSelection(state, playlists, -1);
    check(state.musicTracks.selectedRow == 3 &&
              state.musicTracks.scrollOffset == 0,
          "left at the edge returns to the prior page and same row");
    controller.moveTrackSelection(state, playlists, 2);
    check(state.musicTracks.selectedRow == 3,
          "incomplete final row does not select a missing track");

    state.musicPlaylistIndex = -1;
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "invalid active playlist resets track selection");

    return failures == 0 ? 0 : 1;
}
