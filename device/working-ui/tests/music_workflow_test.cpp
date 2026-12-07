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
#include <cstdint>
#include <iomanip>
#include <sstream>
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

std::string stateId(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char c : value) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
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
          "sequential playlist wrapping restarts the destination at the beginning");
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
          "natural completion continues to loop at the beginning of the next track");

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
    shuffledWorkflow.setLegacyPlaybackDefaults(true);
    check(shuffledWorkflow.resumePlaylist(0),
          "opens a playlist with shuffle enabled");
    const int shuffledStart = shuffledWorkflow.currentTrackIndex();
    check(shuffledWorkflow.nextTrack() &&
          shuffledWorkflow.currentTrackIndex() != shuffledStart &&
          KiddosServices::lastStartPosition == 0.0,
          "shuffle-selected track begins at the start");
    check(shuffledWorkflow.nextTrack() &&
          shuffledWorkflow.currentTrackIndex() == shuffledStart &&
          KiddosServices::lastStartPosition == 0.0,
          "shuffled playlist wraps to its first item at the beginning");
    check(shuffledWorkflow.previousTrack() &&
          shuffledWorkflow.currentTrackIndex() != shuffledStart &&
          KiddosServices::lastStartPosition == 0.0,
          "previous wraps across the shuffled playlist boundary");
    isPlaying = false;
    check(shuffledWorkflow.advanceIfFinished() &&
          shuffledWorkflow.currentTrackIndex() == shuffledStart &&
          KiddosServices::lastStartPosition == 0.0,
          "natural completion wraps the shuffled playlist to its first track");
    isPlaying = false;
    check(shuffledWorkflow.advanceIfFinished() &&
          shuffledWorkflow.currentTrackIndex() != shuffledStart &&
          KiddosServices::lastStartPosition == 0.0,
          "natural progression continues after wrapping the shuffled playlist");
    shuffledWorkflow.stop();

    resetPlayback();
    MusicWorkflow optionsWorkflow;
    optionsWorkflow.setLegacyPlaybackDefaults(false);
    check(optionsWorkflow.playTrack(1, 0),
          "starts a separate playlist before preference persistence checks");
    check(!optionsWorkflow.shuffleEnabled(),
          "shuffle defaults off");
    check(optionsWorkflow.toggleShuffle() &&
          optionsWorkflow.shuffleEnabled(),
          "child player toggles shuffle on");
    optionsWorkflow.stop();
    resetPlayback();
    MusicWorkflow restoredOptionsWorkflow;
    check(restoredOptionsWorkflow.playTrack(1, 0) &&
          restoredOptionsWorkflow.shuffleEnabled(),
          "shuffle preference persists for its playlist");
    const auto optionPath = std::filesystem::path(created) /
        (stateId("/music/two") + ".options");
    std::ifstream savedOptions(optionPath);
    std::string optionsHeader;
    std::string shuffleValue;
    std::string obsoleteRepeat;
    std::getline(savedOptions, optionsHeader);
    std::getline(savedOptions, shuffleValue);
    std::getline(savedOptions, obsoleteRepeat);
    check(optionsHeader == "KIDDOS_MUSIC_OPTIONS_V2" &&
          shuffleValue == "1" && obsoleteRepeat.empty(),
          "new playlist options persist shuffle without obsolete repeat state");
    restoredOptionsWorkflow.stop();

    const auto legacyOptionsPath = std::filesystem::path(created) /
        (stateId("/music/one") + ".options");
    {
        std::ofstream legacy(legacyOptionsPath);
        legacy << "KIDDOS_MUSIC_OPTIONS_V1\n1 0\n";
    }
    resetPlayback();
    MusicWorkflow legacyOptionsWorkflow;
    check(legacyOptionsWorkflow.playTrack(0, 0) &&
          legacyOptionsWorkflow.shuffleEnabled(),
          "legacy per-playlist repeat field is ignored while shuffle is retained");
    std::ifstream migratedLegacyOptions(legacyOptionsPath);
    std::getline(migratedLegacyOptions, optionsHeader);
    std::getline(migratedLegacyOptions, shuffleValue);
    std::getline(migratedLegacyOptions, obsoleteRepeat);
    check(optionsHeader == "KIDDOS_MUSIC_OPTIONS_V2" &&
          shuffleValue == "1" && obsoleteRepeat.empty() &&
          std::filesystem::exists(legacyOptionsPath.string() + ".pre-v2"),
          "legacy repeat state is discarded atomically after retaining a rollback copy");
    check(legacyOptionsWorkflow.toggleShuffle(),
          "saving migrated playlist options remains available");
    std::ifstream migratedOptions(legacyOptionsPath);
    std::getline(migratedOptions, optionsHeader);
    std::getline(migratedOptions, shuffleValue);
    std::getline(migratedOptions, obsoleteRepeat);
    check(optionsHeader == "KIDDOS_MUSIC_OPTIONS_V2" &&
          shuffleValue == "0" && obsoleteRepeat.empty(),
          "legacy playlist preferences migrate to shuffle-only format");
    legacyOptionsWorkflow.stop();

    std::filesystem::remove_all(stateDirectory);

    return failures == 0 ? 0 : 1;
}
