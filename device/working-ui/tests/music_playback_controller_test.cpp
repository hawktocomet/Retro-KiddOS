/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 hawktocomet */

#include "../app/MusicPlaybackController.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/MusicWorkflow.hpp"
#include "../ui/UI.hpp"

#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
std::vector<KiddosMusicPlaylist> playlists;
bool isPlaying = false;
bool isPaused = false;
double positionSeconds = 0.0;
std::string playbackArtist = "Test Artist";
std::string playbackAlbum = "Test Album";
std::vector<std::string> madeText;
std::vector<std::string> artworkPaths;
std::vector<double> startPositions;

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
    KiddosMusicPlaylist longer;
    longer.title = "Five Track Test";
    longer.artwork = "/music/five-track-cover.jpg";
    longer.tracks = {
        MusicTrack{"One", "/music/five/01.mp3"},
        MusicTrack{"Two", "/music/five/02.mp3"},
        MusicTrack{"Three", "/music/five/03.mp3"},
        MusicTrack{"Four", "/music/five/04.mp3"},
        MusicTrack{"Five", "/music/five/05.mp3"}
    };
    playlists = {playlist, longer};
}
} // namespace

namespace KiddosServices {
bool loadMusic() { return true; }
const std::vector<KiddosMusicPlaylist>& musicPlaylists() { return playlists; }

bool launchMusic(const MusicTrack&, double startPosition) {
    startPositions.push_back(startPosition);
    positionSeconds = startPosition;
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
bool seekMusic(double position) {
    if (!isPlaying && !isPaused) return false;
    positionSeconds = position;
    return true;
}
bool musicPaused() { return isPaused; }
bool musicPlaying() { return isPlaying; }
bool musicEndedNaturally() { return true; }
bool queryMusicPlaybackState(MusicPlaybackState& state, bool positionOnly) {
    if (!isPlaying && !isPaused) return false;
    state.positionSeconds = positionSeconds;
    state.hasPosition = true;
    if (positionOnly) return true;
    state.durationSeconds = 120.0;
    state.artist = playbackArtist;
    state.album = playbackAlbum;
    state.hasPosition = true;
    state.hasDuration = true;
    return true;
}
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
    std::string stateDirectory = "/tmp/kiddos-music-controller-test-XXXXXX";
    char* created = mkdtemp(stateDirectory.data());
    check(created != nullptr, "creates isolated playlist state directory");
    check(setenv("KIDDOS_MUSIC_STATE_DIR", created, 1) == 0,
          "uses isolated music state for controller regression");
    setupCatalog();
    KiddosServices::MusicWorkflow workflow;
    KiddosApp::MusicPlaybackController controller(workflow);
    UI ui{};

    check(controller.playSelectedTrack(ui, 0, 0),
          "starts a selected track and refreshes Now Playing resources");
    check(madeText.size() >= 4 &&
              madeText[0] == "Track One" &&
              madeText[1] == "TRACK 01 OF 02",
          "refreshes track, compact count, artist, and progress on track changes");
    check(std::find(madeText.begin(), madeText.end(),
                    "Test Artist  /  Test Album") != madeText.end(),
          "displays embedded artist and album metadata when available");
    check(artworkPaths.size() == 1 &&
              artworkPaths.back() == "/music/playlist.jpg",
          "loads playlist artwork");

    check(controller.nextTrack(ui) && controller.currentTrackIndex() == 1,
          "next track changes playback and refreshes resources");
    check(startPositions.back() == 0.0,
          "next track launches at the beginning");
    check(std::find(madeText.begin(), madeText.end(), "Track Two") !=
              madeText.end(),
          "next track refreshes the displayed title");

    check(controller.togglePause(ui) && controller.paused(),
          "pause is forwarded to MusicWorkflow");
    check(controller.closeIfPlaybackEnded(KiddosNavigation::NowPlaying) ==
              KiddosNavigation::NowPlaying,
          "paused playback does not close Now Playing");

    check(controller.togglePause(ui) && controller.playing(),
          "playback resumes");
    check(startPositions.size() == 2 && startPositions.back() == 0.0,
          "pause/resume does not relaunch the track");
    isPlaying = false;
    check(controller.advanceIfFinished(ui),
          "natural completion advances and refreshes the next track");

    isPlaying = false;
    check(controller.closeIfPlaybackEnded(KiddosNavigation::NowPlaying) ==
              KiddosNavigation::Home,
          "finished playback returns directly to Home");
    check(controller.closeIfPlaybackEnded(KiddosNavigation::Music) ==
              KiddosNavigation::Music,
          "playback completion does not change unrelated screens");

    check(controller.playSelectedTrack(ui, 0, 1),
          "selects the track to checkpoint before playlist exit");
    positionSeconds = 41.0;
    controller.updateProgress(ui);
    controller.stopAndRemember(ui);
    KiddosScreens::MediaBrowserState browser{};
    check(controller.playPlaylist(ui, 0, browser) &&
          controller.currentTrackIndex() == 1 &&
          startPositions.back() == 41.0,
          "reopening a playlist restores its session checkpoint");
    check(controller.playSelectedTrack(ui, 0, 1) &&
          startPositions.back() == 0.0,
          "grid selection restarts even the checkpointed track from zero");

    playbackArtist.clear();
    playbackAlbum.clear();
    check(controller.updateProgress(ui),
          "music progress updates when optional metadata is missing");
    check(std::find(madeText.begin(), madeText.end(), "Unknown artist") !=
              madeText.end(),
          "missing artist and album use a readable fallback label");

    check(controller.playSelectedTrack(ui, 1, 4) &&
              controller.currentPlaylistIndex() == 1 &&
              controller.currentTrackIndex() == 4 &&
              startPositions.back() == 0.0,
          "selecting the fifth item in a larger playlist starts at zero");
    check(std::find(madeText.begin(), madeText.end(), "Five") !=
              madeText.end(),
          "fifth-track selection refreshes the Now Playing title");
    playlists[1].tracks[4].title.clear();
    check(controller.playSelectedTrack(ui, 1, 4) &&
              std::find(madeText.begin(), madeText.end(), "Unknown track") !=
                  madeText.end(),
          "missing title metadata uses a readable fallback");

    std::filesystem::remove_all(stateDirectory);
    std::cout << "PASS: MusicPlaybackController coordination tests\n";
    return 0;
}
