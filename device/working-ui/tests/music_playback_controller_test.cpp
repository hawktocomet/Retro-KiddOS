/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#include "../app/MusicPlaybackController.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "../ui/UI.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
std::vector<KiddosMusicPlaylist> playlists;
bool isPlaying = false;
bool isPaused = false;
std::vector<std::string> madeText;
std::vector<std::string> artworkPaths;

void check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

void setupCatalog() {
    KiddosMusicPlaylist playlist;
    playlist.title = "Test Playlist";
    playlist.artwork = "/music/playlist.jpg";
    playlist.tracks = {
        MusicTrack{"Track One", "/music/one.mp3"},
        MusicTrack{"Track Two", "/music/two.mp3"}
    };
    playlists = {playlist};
}
} // namespace

namespace KiddosServices {
bool loadMusic() { return true; }
const std::vector<KiddosMusicPlaylist>& musicPlaylists() { return playlists; }

bool launchMusic(const MusicTrack&) {
    isPlaying = true;
    isPaused = false;
    return true;
}
void stopMusic() {
    isPlaying = false;
    isPaused = false;
}
bool pauseMusic() {
    if (!isPlaying || isPaused) return false;
    isPaused = true;
    isPlaying = false;
    return true;
}
bool resumeMusic() {
    if (!isPaused) return false;
    isPaused = false;
    isPlaying = true;
    return true;
}
bool musicPaused() { return isPaused; }
bool musicPlaying() { return isPlaying; }
} // namespace KiddosServices

Text makeText(SDL_Renderer*, TTF_Font*, const char* value, SDL_Color) {
    madeText.emplace_back(value ? value : "");
    return {};
}

void destroyText(Text& text) {
    text = {};
}

bool loadMusicArtwork(UI&, const std::string& path) {
    artworkPaths.push_back(path);
    return true;
}

int main() {
    setupCatalog();
    KiddosServices::MusicWorkflow workflow;
    KiddosApp::MusicPlaybackController controller(workflow);
    UI ui{};

    check(controller.openNowPlaying(KiddosNavigation::Home) ==
              KiddosNavigation::Home,
          "does not open Now Playing when music is stopped");

    check(controller.playSelectedTrack(ui, 0, 0),
          "starts a selected track and refreshes Now Playing resources");
    check(madeText.size() == 2 &&
              madeText[0] == "Test Playlist" &&
              madeText[1] == "Track One",
          "refreshes playlist and track labels");
    check(artworkPaths.size() == 1 &&
              artworkPaths.back() == "/music/playlist.jpg",
          "loads playlist artwork");

    check(controller.openNowPlaying(KiddosNavigation::MusicPlaylist) ==
              KiddosNavigation::NowPlaying,
          "opens Now Playing from the playlist");
    check(controller.closeNowPlaying() == KiddosNavigation::MusicPlaylist,
          "remembers playlist as the return screen");

    check(controller.openNowPlaying(KiddosNavigation::NowPlaying) ==
              KiddosNavigation::NowPlaying &&
              controller.closeNowPlaying() == KiddosNavigation::MusicPlaylist,
          "opening an already-open Now Playing screen preserves its return");

    check(controller.nextTrack(ui) && controller.currentTrackIndex() == 1,
          "next track changes playback and refreshes resources");
    check(madeText.back() == "Track Two",
          "next track refreshes the displayed title");

    check(controller.togglePause() && controller.paused(),
          "pause is forwarded to MusicWorkflow");
    check(controller.closeIfPlaybackEnded(KiddosNavigation::NowPlaying) ==
              KiddosNavigation::NowPlaying,
          "paused playback does not close Now Playing");

    check(controller.togglePause() && controller.playing(),
          "playback resumes");
    isPlaying = false;
    check(controller.advanceIfFinished(ui),
          "natural completion advances and refreshes the next track");

    isPlaying = false;
    check(controller.closeIfPlaybackEnded(KiddosNavigation::NowPlaying) ==
              KiddosNavigation::MusicPlaylist,
          "finished playback returns to the remembered screen");
    check(controller.closeIfPlaybackEnded(KiddosNavigation::Music) ==
              KiddosNavigation::Music,
          "playback completion does not change unrelated screens");

    std::cout << "PASS: MusicPlaybackController coordination tests\n";
    return 0;
}
