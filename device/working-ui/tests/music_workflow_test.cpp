// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MusicWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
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
    check(KiddosServices::lastStartPosition == 0.0,
          "a selected track always starts at the beginning");
    check(workflow.currentPlaylistIndex() == 0 &&
          workflow.currentTrackIndex() == 0 &&
          workflow.currentPath() == "/music/a.mp3",
          "records current playlist, track, and path");
    check(launches == 1, "launches the track once");

    check(workflow.nextTrack() && workflow.currentTrackIndex() == 1,
          "next track advances");
    check(KiddosServices::lastStartPosition == 0.0,
          "next track starts the destination at the beginning");
    check(workflow.nextTrack() && workflow.currentTrackIndex() == 0,
          "next track wraps at playlist end");
    check(KiddosServices::lastStartPosition == 0.0,
          "repeat progression restarts the destination at the beginning");
    check(workflow.previousTrack() && workflow.currentTrackIndex() == 1,
          "previous track wraps at playlist beginning");
    check(KiddosServices::lastStartPosition == 0.0,
          "previous track starts the destination at the beginning");

    check(workflow.togglePause() && workflow.paused(),
          "pause toggle pauses playback");
    const int launchesBeforeResume = launches;
    isPlaying = false;
    isPaused = true;
    check(workflow.togglePause() && workflow.playing() &&
          launches == launchesBeforeResume,
          "pause/resume continues the current player without relaunching");

    check(workflow.togglePause() && workflow.paused(),
          "current playback can be paused before explicit reselection");
    const int launchesBeforeSelection = launches;
    check(workflow.playTrack(0, 1) && workflow.playing() &&
          launches == launchesBeforeSelection + 1 &&
          KiddosServices::lastStartPosition == 0.0,
          "explicit selection restarts a paused track from the beginning");

    isPlaying = false;
    check(workflow.advanceIfFinished() && workflow.currentTrackIndex() == 0,
          "natural completion advances to next track");
    check(KiddosServices::lastStartPosition == 0.0,
          "natural progression starts the next track at the beginning");
    isPlaying = false;
    check(workflow.advanceIfFinished() && workflow.currentTrackIndex() == 1,
          "natural completion loops within playlist");
    check(KiddosServices::lastStartPosition == 0.0,
          "repeat playback starts a completed track at the beginning");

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
    const auto checkpoint = *std::filesystem::directory_iterator(created);
    std::ifstream checkpointInput(checkpoint.path());
    std::string checkpointHeader;
    std::getline(checkpointInput, checkpointHeader);
    check(std::distance(std::filesystem::directory_iterator(created),
                        std::filesystem::directory_iterator{}) == 1 &&
          checkpointHeader == "KIDDOS_MUSIC_STATE_V1",
          "one existing V1 checkpoint represents the playlist session");

    resetPlayback();
    MusicWorkflow explicitWorkflow;
    check(explicitWorkflow.playTrack(0, 0) &&
          KiddosServices::lastStartPosition == 0.0,
          "explicitly selecting another track ignores the saved session position");
    check(explicitWorkflow.playTrack(0, 1) &&
          KiddosServices::lastStartPosition == 0.0,
          "explicitly selecting the checkpointed track also starts at zero");

    resetPlayback();
    MusicWorkflow reopenedWorkflow;
    check(reopenedWorkflow.resumePlaylist(0) &&
          reopenedWorkflow.currentTrackIndex() == 1 &&
          KiddosServices::lastStartPosition == 33.0,
          "reopening a playlist restores the existing session track and position");
    check(reopenedWorkflow.previousTrack() &&
          KiddosServices::lastStartPosition == 0.0,
          "previous from a restored session starts the destination at zero");
    check(reopenedWorkflow.nextTrack() &&
          reopenedWorkflow.currentTrackIndex() == 1 &&
          KiddosServices::lastStartPosition == 0.0,
          "next to the previously checkpointed track starts it at zero");

    resetPlayback();
    MusicWorkflow shuffledWorkflow;
    shuffledWorkflow.setLegacyPlaybackDefaults(true, true);
    check(shuffledWorkflow.resumePlaylist(0),
          "opens a playlist with shuffle enabled");
    check(shuffledWorkflow.nextTrack() &&
          KiddosServices::lastStartPosition == 0.0,
          "shuffle-selected tracks begin at the start");
    shuffledWorkflow.stop();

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
