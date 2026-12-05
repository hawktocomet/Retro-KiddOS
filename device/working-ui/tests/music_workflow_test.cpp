// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MusicWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
std::vector<KiddosMusicPlaylist> playlists;
bool isPlaying = false;
bool isPaused = false;
bool launchSucceeds = true;
double position = 0.0;
int launches = 0;
int pauses = 0;
int resumes = 0;
int stops = 0;
int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

MusicTrack track(const char* title, const char* path) {
    return MusicTrack{title, path};
}

void resetPlayback() {
    isPlaying = false;
    isPaused = false;
    launchSucceeds = true;
    position = 0.0;
    launches = pauses = resumes = stops = 0;
}

void setupCatalog() {
    playlists.clear();
    KiddosMusicPlaylist first;
    first.title = "Playlist One";
    first.path = "/music/one";
    first.artwork = "/music/one.png";
    first.tracks = {
        track("Track A", "/music/a.mp3"),
        track("Track B", "/music/b.mp3")
    };
    KiddosMusicPlaylist second;
    second.title = "Playlist Two";
    second.path = "/music/two";
    second.tracks = {track("Track C", "/music/c.mp3")};
    playlists = {first, second};
}
}

namespace KiddosServices {
bool loadMusic() { return true; }
const std::vector<KiddosMusicPlaylist>& musicPlaylists() { return playlists; }

double lastStartPosition = 0.0;
bool launchMusic(const MusicTrack&, double startPosition) {
    ++launches;
    if (!launchSucceeds) return false;
    isPlaying = true;
    isPaused = false;
    position = startPosition;
    lastStartPosition = startPosition;
    return true;
}
void stopMusic() {
    ++stops;
    isPlaying = false;
    isPaused = false;
}
bool pauseMusic() {
    ++pauses;
    if (!isPlaying || isPaused) return false;
    isPaused = true;
    return true;
}
bool resumeMusic() {
    ++resumes;
    if (!isPaused) return false;
    isPaused = false;
    isPlaying = true;
    return true;
}
bool musicPaused() { return isPaused; }
bool musicPlaying() { return isPlaying; }
bool queryMusicPlaybackState(MusicPlaybackState& state) {
    if (!isPlaying && !isPaused) return false;
    state.positionSeconds = position;
    state.durationSeconds = 120.0;
    state.hasPosition = true;
    state.hasDuration = true;
    return true;
}
}

int main() {
    using KiddosServices::MusicWorkflow;

    setupCatalog();
    std::string stateDirectory = "/tmp/kiddos-music-workflow-test-XXXXXX";
    char* created = mkdtemp(stateDirectory.data());
    if (!created) return 1;
    setenv("KIDDOS_MUSIC_STATE_DIR", created, 1);
    resetPlayback();
    MusicWorkflow workflow;

    check(workflow.playTrack(0, 0), "starts selected track");
    check(workflow.currentPlaylistIndex() == 0 &&
          workflow.currentTrackIndex() == 0 &&
          workflow.currentPath() == "/music/a.mp3",
          "records current playlist, track, and path");
    check(launches == 1, "launches the track once");

    check(workflow.nextTrack() && workflow.currentTrackIndex() == 1,
          "next track advances");
    check(workflow.nextTrack() && workflow.currentTrackIndex() == 0,
          "next track wraps at playlist end");
    check(workflow.previousTrack() && workflow.currentTrackIndex() == 1,
          "previous track wraps at playlist beginning");

    check(workflow.togglePause() && workflow.paused(),
          "pause toggle pauses playback");
    const int launchesBeforeResume = launches;
    check(workflow.playTrack(0, 1) && workflow.playing() &&
          launches == launchesBeforeResume,
          "selecting the same paused track resumes instead of relaunching");

    isPlaying = false;
    isPaused = true;
    check(workflow.togglePause(),
          "music can be resumed after being paused");
    isPlaying = false;
    check(workflow.advanceIfFinished() && workflow.currentTrackIndex() == 0,
          "natural completion advances to next track");
    isPlaying = false;
    check(workflow.advanceIfFinished() && workflow.currentTrackIndex() == 1,
          "natural completion loops within playlist");

    isPaused = true;
    check(!workflow.advanceIfFinished() && workflow.currentTrackIndex() == 1,
          "paused playback does not auto-advance");
    isPaused = false;
    isPlaying = true;

    playlists = {playlists[1], playlists[0]};
    check(workflow.restoreCurrentTrack() &&
          workflow.currentPlaylistIndex() == 1 &&
          workflow.currentTrackIndex() == 1,
          "restores track indices by file path after catalog reorder");

    playlists = {playlists[0]};
    check(!workflow.restoreCurrentTrack() &&
          workflow.currentPlaylistIndex() == -1 &&
          workflow.currentTrackIndex() == -1 &&
          workflow.currentPath() == "/music/b.mp3",
          "missing catalog track clears indices but preserves playing path");

    setupCatalog();
    resetPlayback();
    check(!workflow.playTrack(9, 0), "rejects invalid playlist index");
    check(!workflow.playTrack(0, 9), "rejects invalid track index");

    check(workflow.playTrack(0, 0), "starts track before failed-launch test");
    launchSucceeds = false;
    check(!workflow.nextTrack(), "reports a failed next-track launch");
    check(workflow.currentTrackIndex() == 0,
          "failed manual track change preserves prior playback state");

    launchSucceeds = true;
    check(workflow.playTrack(0, 1), "starts track before completion test");
    isPlaying = false;
    launchSucceeds = false;
    check(!workflow.advanceIfFinished() &&
          workflow.currentPlaylistIndex() == -1 &&
          workflow.currentTrackIndex() == -1 &&
          workflow.currentPath().empty(),
          "failed automatic advance clears completed playback state");

    workflow.stop();
    check(stops == 1, "stop delegates to music launcher");

    resetPlayback();
    MusicWorkflow bookmarkWorkflow;
    check(bookmarkWorkflow.playTrack(0, 1),
          "starts a track before saving a resume position");
    position = 33.0;
    bookmarkWorkflow.stop();
    check(bookmarkWorkflow.resumeTrackIndex(0) == 1 &&
          bookmarkWorkflow.resumePositionSeconds(0, 1) == 33.0,
          "stopping music saves the selected track and playback position per playlist");
    check(bookmarkWorkflow.playTrack(0, 1) &&
          KiddosServices::lastStartPosition == 33.0,
          "reopening a playlist restores the saved playback position");
    bookmarkWorkflow.stop();

    resetPlayback();
    MusicWorkflow noRepeatWorkflow;
    noRepeatWorkflow.setLegacyPlaybackDefaults(false, false);
    check(noRepeatWorkflow.playTrack(0, 0),
          "starts a playlist with repeat disabled");
    isPlaying = false;
    check(noRepeatWorkflow.advanceIfFinished() &&
          noRepeatWorkflow.currentTrackIndex() == 1,
          "repeat-off playback advances within the playlist");
    isPlaying = false;
    check(!noRepeatWorkflow.advanceIfFinished() &&
          noRepeatWorkflow.currentTrackIndex() == -1,
          "repeat-off playback ends after the final track");

    resetPlayback();
    MusicWorkflow optionsWorkflow;
    check(optionsWorkflow.playTrack(1, 0),
          "starts a separate playlist before preference persistence checks");
    check(!optionsWorkflow.shuffleEnabled() &&
          optionsWorkflow.repeatPlaylistEnabled(),
          "shuffle defaults off and repeat defaults on");
    check(optionsWorkflow.toggleShuffle() &&
          optionsWorkflow.shuffleEnabled(),
          "child player toggles shuffle on");
    check(optionsWorkflow.toggleRepeatPlaylist() &&
          !optionsWorkflow.repeatPlaylistEnabled(),
          "child player toggles repeat off");
    optionsWorkflow.stop();
    resetPlayback();
    MusicWorkflow restoredOptionsWorkflow;
    check(restoredOptionsWorkflow.playTrack(1, 0) &&
          restoredOptionsWorkflow.shuffleEnabled() &&
          !restoredOptionsWorkflow.repeatPlaylistEnabled(),
          "shuffle and repeat preferences persist for their playlist");
    restoredOptionsWorkflow.stop();

    std::filesystem::remove_all(stateDirectory);

    return failures == 0 ? 0 : 1;
}
