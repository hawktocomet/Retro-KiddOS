// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/MusicBrowserController.hpp"
#include "../screens/MusicTrackListLayout.hpp"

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
    state.musicTracks.scrollOffset = 8;
    check(controller.openSelectedPlaylist(state, playlists),
          "reopen same playlist");
    check(state.musicTracks.selectedRow == 12 &&
              state.musicTracks.scrollOffset == 8,
          "same playlist preserves selection while keeping it in the five-row view");

    state.music.selectedRow = 1;
    check(controller.openSelectedPlaylist(state, playlists),
          "switch playlist");
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "switching playlist resets track selection");

    state.musicTracks.selectedRow = 19;
    state.musicTracks.scrollOffset = 15;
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
    controller.moveTrackSelection(state, playlists, 1);
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 3,
          "vertical navigation moves one track per step");
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 4 &&
              state.musicTracks.scrollOffset == 0,
          "fifth item is visible on the initial five-row view");
    controller.moveTrackSelection(state, playlists, -1);
    check(state.musicTracks.selectedRow == 3 &&
              state.musicTracks.scrollOffset == 0,
          "Up returns to earlier tracks without page jumps");

    state.music.selectedRow = 0;
    check(!controller.openSelectedPlaylist(state, playlists),
          "empty playlist rejected");
    state.music.selectedRow = 99;
    check(!controller.openSelectedPlaylist(state, playlists),
          "invalid playlist index rejected");

    state.musicPlaylistIndex = 1;
    state.musicTracks.selectedRow = 0;
    state.musicTracks.scrollOffset = 0;
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 1 &&
              state.musicTracks.scrollOffset == 0,
          "first Down step advances one row");
    controller.moveTrackSelection(state, playlists, 3);
    check(state.musicTracks.selectedRow == 2 &&
              state.musicTracks.scrollOffset == 0,
          "short playlist clamps at its final track");

    state.musicPlaylistIndex = 3;
    state.musicTracks.selectedRow = 0;
    state.musicTracks.scrollOffset = 0;
    for (int i = 0; i < 19; ++i)
        controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 19 &&
              state.musicTracks.scrollOffset == 15,
          "large playlist scrolls to keep its last track visible");
    controller.moveTrackSelection(state, playlists, -18);
    check(state.musicTracks.selectedRow == 1 &&
              state.musicTracks.scrollOffset == 1,
          "large playlist scrolls smoothly back to earlier rows");
    controller.moveTrackSelection(state, playlists, -1);
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "large playlist restores its first row");
    controller.moveTrackSelection(state, playlists, 100);
    check(state.musicTracks.selectedRow == 19 &&
              state.musicTracks.scrollOffset == 15,
          "large movement clamps selection and scroll at playlist end");

    KiddosUI::MusicTrackListScroll scroll;
    scroll.snapTo(0, 100);
    scroll.transitionTo(1, 110);
    check(scroll.position(110) == 0.0f && scroll.position(240) == 1.0f,
          "scroll animation starts smoothly and reaches its target");
    check(scroll.cacheStart(110) == 0 && scroll.cacheStart(240) == 1,
          "scroll cache includes entering rows during transitions");

    state.musicPlaylistIndex = -1;
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "invalid active playlist resets track selection");

    return failures == 0 ? 0 : 1;
}
