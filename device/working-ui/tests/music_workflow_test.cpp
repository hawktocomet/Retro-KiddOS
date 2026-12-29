// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MusicWorkflow.hpp"
#include "../services/MusicCatalog.hpp"
#include "../services/MusicLauncher.hpp"
#include "../services/StoryProgressStore.hpp"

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
bool endedNaturally = true;
bool launchSucceeds = true;
bool seekSucceeds = true;
double position = 0.0;
int launches = 0;
int pauses = 0;
int resumes = 0;
int stops = 0;
int seeks = 0;
int positionQueries = 0;
int fullQueries = 0;
double lastSeekPosition = 0.0;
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
    endedNaturally = true;
    launchSucceeds = true;
    seekSucceeds = true;
    position = 0.0;
    launches = pauses = resumes = stops = seeks = 0;
    positionQueries = fullQueries = 0;
    lastSeekPosition = 0.0;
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

std::filesystem::path makeAudioFile(const std::filesystem::path& directory,
                                    const std::string& name,
                                    const std::string& contents = "audio-data") {
    std::filesystem::create_directories(directory);
    const auto path = directory / name;
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << contents;
    return path;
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
bool seekMusic(double positionSeconds) {
    ++seeks;
    lastSeekPosition = positionSeconds;
    if ((!isPlaying && !isPaused) || !seekSucceeds) return false;
    position = positionSeconds;
    return true;
}
bool musicPaused() { return isPaused; }
bool musicPlaying() { return isPlaying; }
bool musicEndedNaturally() { return endedNaturally; }
bool queryMusicPlaybackState(MusicPlaybackState& state, bool positionOnly) {
    if (positionOnly) ++positionQueries;
    else ++fullQueries;
    if (!isPlaying && !isPaused) return false;
    state.positionSeconds = position;
    state.hasPosition = true;
    if (positionOnly) return true;
    state.durationSeconds = 120.0;
    state.hasPosition = true;
    state.hasDuration = true;
    return true;
}
}

int main() {
    using KiddosServices::MusicWorkflow;
    using KiddosServices::StoryProgress;
    using KiddosServices::StoryProgressStore;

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
    const int beforeFullStop = fullQueries;
    const int beforePositionStop = positionQueries;
    bookmarkWorkflow.stop();
    check(fullQueries == beforeFullStop && positionQueries == beforePositionStop + 1,
          "music exit queries only the playback position");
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

    const std::filesystem::path fixtureRoot =
        std::filesystem::path(created) / "story-fixtures";
    const auto singleFile = makeAudioFile(
        fixtureRoot / "single", "Bedtime Story.mp3");
    KiddosMusicPlaylist singleStory;
    singleStory.title = "Bedtime Story";
    singleStory.path = (fixtureRoot / "single").string();
    singleStory.playbackMode = MusicPlaybackMode::Story;
    singleStory.tracks = {{"Bedtime Story", singleFile.string()}};

    StoryProgressStore storyStore(created);
    playlists = {singleStory};
    resetPlayback();
    MusicWorkflow singleStoryWorkflow;
    check(singleStoryWorkflow.resumePlaylist(0) &&
          KiddosServices::lastStartPosition == 0.0,
          "single-file Story audiobook starts at the beginning without saved progress");
    check(!singleStoryWorkflow.shuffleEnabled() &&
          !singleStoryWorkflow.toggleShuffle(),
          "Story mode disables shuffle");
    position = 4.0;
    const int beforeStoryFull = fullQueries;
    const int beforeStoryPosition = positionQueries;
    check(singleStoryWorkflow.checkpointProgress(),
          "Story playback checkpoints its current position");
    check(fullQueries == beforeStoryFull && positionQueries == beforeStoryPosition + 1,
          "Story checkpoint queries only the playback position");
    StoryProgress savedSingleStory;
    check(storyStore.load(singleStory.path, savedSingleStory) &&
          savedSingleStory.positionSeconds == 4.0,
          "single-file progress is stored independently in a Story state file");
    {
        std::ofstream interrupted(
            storyStore.pathForPlaylist(singleStory.path).string() +
                ".tmp.interrupted");
        interrupted << "partial checkpoint";
    }
    StoryProgress afterInterruptedWrite;
    check(storyStore.load(singleStory.path, afterInterruptedWrite) &&
          afterInterruptedWrite.positionSeconds == 4.0,
          "an interrupted temporary write leaves the previous checkpoint readable");
    singleStoryWorkflow.stop();

    resetPlayback();
    launchSucceeds = false;
    MusicWorkflow interruptedStartup;
    check(!interruptedStartup.resumePlaylist(0),
          "failed Story launch leaves its rewind attempt recoverable");
    StoryProgress interruptedStartupProgress;
    check(storyStore.load(singleStory.path, interruptedStartupProgress) &&
          interruptedStartupProgress.rewindPending &&
          interruptedStartupProgress.positionSeconds == 0.0,
          "interrupted startup durably records the clamped rewind target");

    resetPlayback();
    MusicWorkflow nearStartResume;
    check(nearStartResume.resumePlaylist(0) &&
          nearStartResume.currentTrackIndex() == 0 &&
          KiddosServices::lastStartPosition == 0.0,
          "resume within ten seconds rewinds only to the beginning");
    StoryProgress clampedStory;
    check(storyStore.load(singleStory.path, clampedStory) &&
          !clampedStory.rewindPending && clampedStory.positionSeconds == 0.0,
          "a successful startup consumes its one-time rewind marker");
    const int launchesBeforeDuplicateResume = launches;
    check(nearStartResume.resumePlaylist(0) &&
          launches == launchesBeforeDuplicateResume &&
          KiddosServices::lastStartPosition == 0.0,
          "repeated initialization while the Story is active does not rewind again");
    check(!nearStartResume.nextTrack() && nearStartResume.currentTrackIndex() == 0,
          "a one-file Story has no next chapter or repeat");
    isPlaying = false;
    check(!nearStartResume.advanceIfFinished() &&
          nearStartResume.currentPath().empty() &&
          !std::filesystem::exists(storyStore.pathForPlaylist(singleStory.path)),
          "natural completion clears single-file audiobook progress");

    const auto chapterOne = makeAudioFile(
        fixtureRoot / "chapters", "Chapter 01.mp3", "chapter-one");
    const auto chapterTwo = makeAudioFile(
        fixtureRoot / "chapters", "Chapter 02.mp3", "chapter-two");
    const auto otherFile = makeAudioFile(
        fixtureRoot / "other-story", "Story.mp3", "other-story");
    KiddosMusicPlaylist chapterStory;
    chapterStory.title = "Chapter Story";
    chapterStory.path = (fixtureRoot / "chapters").string();
    chapterStory.playbackMode = MusicPlaybackMode::Story;
    chapterStory.tracks = {
        {"Chapter 01", chapterOne.string()},
        {"Chapter 02", chapterTwo.string()}
    };
    KiddosMusicPlaylist otherStory;
    otherStory.title = "Other Story";
    otherStory.path = (fixtureRoot / "other-story").string();
    otherStory.playbackMode = MusicPlaybackMode::Story;
    otherStory.tracks = {{"Story", otherFile.string()}};
    playlists = {chapterStory, otherStory};

    resetPlayback();
    MusicWorkflow chapterWorkflow;
    check(chapterWorkflow.resumePlaylist(0),
          "multi-chapter Story starts with its first chapter");
    position = 75.0;
    check(chapterWorkflow.checkpointProgress(),
          "multi-chapter Story records its active chapter and position");
    chapterWorkflow.stop();

    resetPlayback();
    MusicWorkflow restartedChapterWorkflow;
    check(restartedChapterWorkflow.resumePlaylist(0) &&
          restartedChapterWorkflow.currentTrackIndex() == 0 &&
          KiddosServices::lastStartPosition == 65.0,
          "application restart resumes the saved chapter with a ten-second rewind");
    restartedChapterWorkflow.stop();
    check(storyStore.save(chapterStory.path, chapterOne.string(), 65.0, true),
          "an interrupted resume retains its already-rewound target");

    resetPlayback();
    MusicWorkflow interruptedResume;
    check(interruptedResume.resumePlaylist(0) &&
          KiddosServices::lastStartPosition == 65.0,
          "a pending rewind marker prevents cumulative rewind after interrupted resume");
    StoryProgress recoveredResume;
    check(storyStore.load(chapterStory.path, recoveredResume) &&
          !recoveredResume.rewindPending &&
          recoveredResume.positionSeconds == 65.0,
          "successful recovery consumes the interrupted resume marker");
    const int launchesBeforeDuplicateChapterResume = launches;
    check(interruptedResume.resumePlaylist(0) &&
          launches == launchesBeforeDuplicateChapterResume &&
          KiddosServices::lastStartPosition == 65.0,
          "repeated initialization does not relaunch or cumulatively rewind a Story");
    position = 71.0;
    check(interruptedResume.checkpointProgress(),
          "progress after the rewind clears its one-time pending marker");
    const int seekCountBeforeResume = seeks;
    check(interruptedResume.togglePause() && interruptedResume.paused(),
          "Story pause saves the current position immediately");
    seekSucceeds = false;
    check(!interruptedResume.togglePause() && interruptedResume.paused() &&
          seeks == seekCountBeforeResume + 1 && lastSeekPosition == 61.0,
          "failed Story resume retains its durable rewind target for retry");
    StoryProgress failedSeekProgress;
    check(storyStore.load(chapterStory.path, failedSeekProgress) &&
          failedSeekProgress.rewindPending &&
          failedSeekProgress.positionSeconds == 61.0,
          "failed seek leaves an interrupted-resume marker");
    seekSucceeds = true;
    check(interruptedResume.togglePause() && interruptedResume.playing() &&
          seeks == seekCountBeforeResume + 2 && lastSeekPosition == 61.0 &&
          position == 61.0,
          "retry seeks to the saved target without applying a second rewind");
    StoryProgress resumedProgress;
    check(storyStore.load(chapterStory.path, resumedProgress) &&
          !resumedProgress.rewindPending && resumedProgress.positionSeconds == 61.0,
          "successful paused resume consumes its rewind marker");
    check(interruptedResume.updatePlaybackState() &&
          seeks == seekCountBeforeResume + 2,
          "playback-state refresh does not apply another rewind");
    const int launchesBeforeBackgroundCheckpoint = launches;
    position = 63.0;
    check(interruptedResume.checkpointProgress() &&
          interruptedResume.playing() && launches == launchesBeforeBackgroundCheckpoint,
          "background checkpointing leaves Story audio playing without relaunch or rewind");
    check(interruptedResume.nextTrack() &&
          interruptedResume.currentTrackIndex() == 1 &&
          KiddosServices::lastStartPosition == 0.0,
          "chapter navigation advances sequentially to the next chapter at zero");
    check(interruptedResume.seekRelative(15.0) &&
          lastSeekPosition == 15.0,
          "Story forward seek advances by fifteen seconds");
    check(interruptedResume.seekRelative(-15.0) &&
          lastSeekPosition == 0.0,
          "Story backward seek clamps to the start of the chapter");
    isPlaying = false;
    check(!interruptedResume.advanceIfFinished() &&
          interruptedResume.currentPath().empty() &&
          !std::filesystem::exists(
              storyStore.pathForPlaylist(chapterStory.path)),
          "the final chapter completes naturally without repeating and clears progress");

    resetPlayback();
    MusicWorkflow failedStoryPlayback;
    check(failedStoryPlayback.resumePlaylist(0),
          "abnormal-completion test starts a chapter");
    position = 19.0;
    check(failedStoryPlayback.checkpointProgress(),
          "abnormal-completion test saves its current position");
    isPlaying = false;
    endedNaturally = false;
    check(!failedStoryPlayback.advanceIfFinished() &&
          failedStoryPlayback.currentPath().empty(),
          "an MPV playback error closes Now Playing without advancing chapters");
    StoryProgress failedStoryProgress;
    check(storyStore.load(chapterStory.path, failedStoryProgress) &&
          failedStoryProgress.positionSeconds == 19.0,
          "an abnormal end preserves the last Story checkpoint");

    resetPlayback();
    MusicWorkflow switchingStoryWorkflow;
    check(switchingStoryWorkflow.resumePlaylist(0),
          "playlist-switch test starts the first audiobook");
    position = 21.0;
    check(switchingStoryWorkflow.resumePlaylist(1),
          "switching to another Story playlist starts that audiobook");
    StoryProgress switchedOutStory;
    check(storyStore.load(chapterStory.path, switchedOutStory) &&
          switchedOutStory.trackPath == chapterOne.string() &&
          switchedOutStory.positionSeconds == 21.0,
          "switching playlists checkpoints the Story being left");
    switchingStoryWorkflow.stop();

    resetPlayback();
    MusicWorkflow firstIndependentStory;
    check(firstIndependentStory.resumePlaylist(0),
          "first audiobook starts for independent-progress check");
    position = 24.0;
    check(firstIndependentStory.checkpointProgress(),
          "first audiobook saves its own checkpoint");
    firstIndependentStory.stop();
    resetPlayback();
    MusicWorkflow secondIndependentStory;
    check(secondIndependentStory.resumePlaylist(1),
          "second audiobook starts independently");
    position = 48.0;
    check(secondIndependentStory.checkpointProgress(),
          "second audiobook saves its own checkpoint");
    secondIndependentStory.stop();
    check(std::filesystem::exists(
              storyStore.pathForPlaylist(chapterStory.path)) &&
          std::filesystem::exists(
              storyStore.pathForPlaylist(otherStory.path)),
          "different audiobooks keep separate progress files");
    resetPlayback();
    MusicWorkflow secondIndependentResume;
    check(secondIndependentResume.resumePlaylist(1) &&
          KiddosServices::lastStartPosition == 38.0,
          "reopening one audiobook uses only that playlist's saved position");
    secondIndependentResume.stop();

    const auto changedFile = makeAudioFile(
        fixtureRoot / "changed", "Changed.mp3", "original");
    KiddosMusicPlaylist changedStory;
    changedStory.title = "Changed Story";
    changedStory.path = (fixtureRoot / "changed").string();
    changedStory.playbackMode = MusicPlaybackMode::Story;
    changedStory.tracks = {{"Changed", changedFile.string()}};
    playlists = {changedStory};
    resetPlayback();
    MusicWorkflow changedBefore;
    check(changedBefore.resumePlaylist(0),
          "modified-content test starts the original audio file");
    position = 39.0;
    check(changedBefore.checkpointProgress(),
          "modified-content test records a checkpoint");
    changedBefore.stop();
    {
        std::ofstream replacement(changedFile, std::ios::binary | std::ios::app);
        replacement << "replacement bytes";
    }
    resetPlayback();
    MusicWorkflow changedAfter;
    check(changedAfter.resumePlaylist(0) &&
          KiddosServices::lastStartPosition == 0.0,
          "replaced or modified audio safely starts from the beginning");
    changedAfter.stop();
    resetPlayback();
    MusicWorkflow changedWhilePlaying;
    check(changedWhilePlaying.resumePlaylist(0),
          "changed-content runtime check starts the current audiobook file");
    {
        std::ofstream replacement(changedFile, std::ios::binary | std::ios::app);
        replacement << "changed during playback";
    }
    check(!changedWhilePlaying.checkpointProgress() &&
          changedWhilePlaying.currentPath() == changedFile.string() && isPlaying &&
          KiddosServices::lastStartPosition == 0.0,
          "a chapter replaced during playback restarts from zero with stale progress discarded");

    const auto missingFile = makeAudioFile(
        fixtureRoot / "missing", "Chapter 02.mp3", "missing-chapter");
    const auto availableFile = makeAudioFile(
        fixtureRoot / "missing", "Chapter 01.mp3", "available-chapter");
    KiddosMusicPlaylist missingStory;
    missingStory.title = "Missing Chapter Story";
    missingStory.path = (fixtureRoot / "missing").string();
    missingStory.playbackMode = MusicPlaybackMode::Story;
    missingStory.tracks = {
        {"Chapter 01", availableFile.string()},
        {"Chapter 02", missingFile.string()}
    };
    playlists = {missingStory};
    resetPlayback();
    MusicWorkflow missingBefore;
    check(missingBefore.playTrack(0, 1),
          "missing-content test selects the chapter that will disappear");
    position = 28.0;
    check(missingBefore.checkpointProgress(),
          "missing-content test records the removed chapter position");
    missingBefore.stop();
    std::filesystem::remove(missingFile);
    resetPlayback();
    MusicWorkflow missingAfter;
    check(missingAfter.resumePlaylist(0) &&
          missingAfter.currentTrackIndex() == 0 &&
          KiddosServices::lastStartPosition == 0.0,
          "a missing saved chapter falls back to the first available chapter");
    missingAfter.stop();

    std::filesystem::remove_all(stateDirectory);

    return failures == 0 ? 0 : 1;
}
