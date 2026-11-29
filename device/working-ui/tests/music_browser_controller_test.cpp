// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../app/MusicBrowserController.hpp"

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
    std::vector<::KiddosMusicPlaylist> playlists(4);
    playlists[1].tracks.resize(3);
    playlists[3].tracks.resize(20);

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
    state.musicTracks.scrollOffset = 5;
    check(controller.openSelectedPlaylist(state, playlists),
          "reopen same playlist");
    check(state.musicTracks.selectedRow == 12 &&
              state.musicTracks.scrollOffset == 5,
          "same playlist preserves track selection");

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

    state.music.selectedRow = 0;
    check(!controller.openSelectedPlaylist(state, playlists),
          "empty playlist rejected");
    state.music.selectedRow = 99;
    check(!controller.openSelectedPlaylist(state, playlists),
          "invalid playlist index rejected");

    state.musicPlaylistIndex = 3;
    state.musicTracks.selectedRow = 0;
    state.musicTracks.scrollOffset = 0;
    controller.moveTrackSelection(state, playlists, 12);
    check(state.musicTracks.selectedRow == 12 &&
              state.musicTracks.scrollOffset == 5,
          "track movement scrolls selection into view");

    controller.moveTrackSelection(state, playlists, 100);
    check(state.musicTracks.selectedRow == 19 &&
              state.musicTracks.scrollOffset == 12,
          "track movement clamps at end");

    state.musicPlaylistIndex = -1;
    controller.moveTrackSelection(state, playlists, 1);
    check(state.musicTracks.selectedRow == 0 &&
              state.musicTracks.scrollOffset == 0,
          "invalid active playlist resets track selection");

    return failures == 0 ? 0 : 1;
}
