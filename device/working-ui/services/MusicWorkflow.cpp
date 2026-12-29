// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MusicWorkflow.hpp"

#include "MusicCatalog.hpp"
#include "MusicLauncher.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <cstdint>

namespace KiddosServices {
namespace fs = std::filesystem;
namespace {

struct Bookmark {
    std::string trackPath;
    double position = 0.0;
};

fs::path stateDirectory() {
    const char* overridePath = std::getenv("KIDDOS_MUSIC_STATE_DIR");
    if (overridePath && *overridePath) return overridePath;
    return "/storage/.config/kiddos/music-state";
}

std::string stableId(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char c : value) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

fs::path bookmarkPath(const KiddosMusicPlaylist& playlist) {
    return stateDirectory() / (stableId(playlist.path) + ".conf");
}

fs::path optionsPath(const KiddosMusicPlaylist& playlist) {
    return stateDirectory() / (stableId(playlist.path) + ".options");
}

bool writePlaybackOptions(const fs::path& target, bool shuffle) {
    std::error_code error;
    fs::create_directories(target.parent_path(), error);
    if (error) return false;
    fs::path temporary = target;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << "KIDDOS_MUSIC_OPTIONS_V2\n" << (shuffle ? '1' : '0')
               << '\n';
        if (!output) {
            output.close();
            fs::remove(temporary, error);
            return false;
        }
    }
    fs::rename(temporary, target, error);
    if (error) {
        fs::remove(temporary, error);
        return false;
    }
    return true;
}

bool readBookmark(const KiddosMusicPlaylist& playlist, Bookmark& bookmark) {
    std::ifstream in(bookmarkPath(playlist));
    std::string magic;
    Bookmark loaded;
    if (!std::getline(in, magic) || magic != "KIDDOS_MUSIC_STATE_V1" ||
        !(in >> std::quoted(loaded.trackPath) >> loaded.position) ||
        loaded.trackPath.empty() || !std::isfinite(loaded.position) ||
        loaded.position < 0.0 || loaded.position > 86400.0)
        return false;
    bookmark = std::move(loaded);
    return true;
}

bool writeBookmark(const KiddosMusicPlaylist& playlist,
                   const std::string& trackPath, double position) {
    if (trackPath.empty() || !std::isfinite(position) || position < 0.0 ||
        position > 86400.0)
        return false;
    const fs::path target = bookmarkPath(playlist);
    std::error_code error;
    fs::create_directories(target.parent_path(), error);
    if (error) return false;
    fs::path temporary = target;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out) return false;
        out << "KIDDOS_MUSIC_STATE_V1\n" << std::quoted(trackPath) << ' '
            << std::fixed << std::setprecision(3) << position << '\n';
        if (!out) {
            out.close();
            fs::remove(temporary, error);
            return false;
        }
    }
    fs::rename(temporary, target, error);
    if (error) {
        fs::remove(temporary, error);
        return false;
    }
    return true;
}

} // namespace

bool MusicWorkflow::restoreCurrentTrack() {
    if (currentPath_.empty() || !musicPlaying())
        return false;

    const auto& playlists = musicPlaylists();
    for (std::size_t playlistIndex = 0;
         playlistIndex < playlists.size(); ++playlistIndex) {
        const auto& playlist = playlists[playlistIndex];
        for (std::size_t trackIndex = 0;
             trackIndex < playlist.tracks.size(); ++trackIndex) {
            if (playlist.tracks[trackIndex].path != currentPath_)
                continue;

            currentPlaylist_ = static_cast<int>(playlistIndex);
            currentTrack_ = static_cast<int>(trackIndex);
            (void)loadPlaybackOptions(currentPlaylist_, shuffle_);
            if (playlist.playbackMode == MusicPlaybackMode::Story) {
                shuffle_ = false;
                (void)storyProgress_.identifyFile(currentPath_,
                                                  storyTrackIdentity_);
            }
            buildOrder(currentPlaylist_, currentTrack_);
            updatePlaybackState();
            return true;
        }
    }

    currentPlaylist_ = -1;
    currentTrack_ = -1;
    playbackOrder_.clear();
    playbackOrderCursor_ = -1;
    storyRewindPending_ = false;
    return false;
}

bool MusicWorkflow::playTrack(int playlistIndex, int trackIndex) {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 ||
        playlistIndex >= static_cast<int>(playlists.size()))
        return false;
    const auto& playlist = playlists[static_cast<std::size_t>(playlistIndex)];
    if (trackIndex < 0 || trackIndex >= static_cast<int>(playlist.tracks.size()))
        return false;

    // This entry point represents a deliberate track choice or track change.
    // A playlist session bookmark must never be applied here.
    if (currentPlaylist_ >= 0 && storyMode())
        (void)checkpointProgress();
    return startTrack(playlistIndex, trackIndex, 0.0,
                      playlistIndex != currentPlaylist_);
}

bool MusicWorkflow::resumePlaylist(int playlistIndex) {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 ||
        playlistIndex >= static_cast<int>(playlists.size()))
        return false;

    const auto& playlist = playlists[static_cast<std::size_t>(playlistIndex)];
    if (playlist.tracks.empty()) return false;
    if (playlist.playbackMode == MusicPlaybackMode::Story &&
        currentPlaylist_ == playlistIndex && !currentPath_.empty() &&
        (musicPlaying() || musicPaused()))
        return true;
    if (currentPlaylist_ >= 0 && storyMode() &&
        playlistIndex != currentPlaylist_)
        (void)checkpointProgress();

    int trackIndex = 0;
    double startPosition = 0.0;
    bool rewindPending = false;
    if (playlist.playbackMode == MusicPlaybackMode::Story) {
        StoryProgress progress;
        if (storyProgress_.load(playlist.path, progress)) {
            const auto found = std::find_if(playlist.tracks.begin(),
                playlist.tracks.end(), [&](const MusicTrack& track) {
                    return track.path == progress.trackPath;
                });
            if (found != playlist.tracks.end() &&
                storyProgress_.matchesCurrentFile(progress)) {
                trackIndex = static_cast<int>(found - playlist.tracks.begin());
                startPosition = progress.positionSeconds;
                rewindPending = progress.rewindPending;
                if (!rewindPending && startPosition > 0.0) {
                    startPosition = std::max(0.0, startPosition - 10.0);
                    rewindPending = true;
                    if (!storyProgress_.save(playlist.path,
                            progress.trackPath, startPosition, true)) {
                        // Never rewind when the once-only marker could not be
                        // made durable before launching the resumed audio.
                        startPosition = progress.positionSeconds;
                        rewindPending = false;
                    }
                }
            } else {
                (void)storyProgress_.clear(playlist.path);
            }
        } else {
            (void)storyProgress_.clear(playlist.path);
        }
        return startTrack(playlistIndex, trackIndex, startPosition, true);
    }

    // Existing Music sessions keep their established V1 checkpoint behavior.
    Bookmark bookmark;
    if (readBookmark(playlist, bookmark)) {
        const auto found = std::find_if(playlist.tracks.begin(),
            playlist.tracks.end(), [&](const MusicTrack& track) {
                return track.path == bookmark.trackPath;
            });
        if (found != playlist.tracks.end()) {
            trackIndex = static_cast<int>(found - playlist.tracks.begin());
            startPosition = bookmark.position;
        }
    }
    return startTrack(playlistIndex, trackIndex, startPosition, true);
}

bool MusicWorkflow::startTrack(int playlistIndex, int trackIndex,
                               double startPositionSeconds,
                               bool reloadOptions) {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 ||
        playlistIndex >= static_cast<int>(playlists.size()))
        return false;
    const auto& playlist = playlists[static_cast<std::size_t>(playlistIndex)];
    if (trackIndex < 0 || trackIndex >= static_cast<int>(playlist.tracks.size()) ||
        !std::isfinite(startPositionSeconds) || startPositionSeconds < 0.0 ||
        startPositionSeconds > 86400.0)
        return false;

    bool nextShuffle = shuffle_;
    if (reloadOptions || playlistIndex != currentPlaylist_)
        (void)loadPlaybackOptions(playlistIndex, nextShuffle);
    if (playlist.playbackMode == MusicPlaybackMode::Story)
        nextShuffle = false;

    const auto& selectedTrack = playlist.tracks[static_cast<std::size_t>(trackIndex)];
    StoryFileIdentity selectedIdentity;
    if (playlist.playbackMode == MusicPlaybackMode::Story &&
        !storyProgress_.identifyFile(selectedTrack.path, selectedIdentity))
        return false;
    if (!launchMusic(selectedTrack, startPositionSeconds)) return false;

    shuffle_ = nextShuffle;

    if (playlistIndex != currentPlaylist_ || playbackOrder_.empty())
        buildOrder(playlistIndex, trackIndex);
    else {
        const auto found = std::find(playbackOrder_.begin(),
                                     playbackOrder_.end(), trackIndex);
        if (found != playbackOrder_.end())
            playbackOrderCursor_ = static_cast<int>(found - playbackOrder_.begin());
    }

    currentPlaylist_ = playlistIndex;
    currentTrack_ = trackIndex;
    currentPath_ = selectedTrack.path;
    playbackState_ = {};
    playbackState_.positionSeconds = startPositionSeconds;
    playbackState_.hasPosition = true;
    storyRewindPending_ = false;
    storyRewindTarget_ = startPositionSeconds;
    if (playlist.playbackMode == MusicPlaybackMode::Story) {
        storyTrackIdentity_ = selectedIdentity;
        // Consume a pending marker only after launch succeeds. It may record
        // an interrupted attempt to start at this already-rewound position.
        if (!saveStoryProgress(startPositionSeconds, false))
            std::fprintf(stderr,
                "KiddOS: could not save Story progress for %s\n",
                playlist.title.c_str());
    }
    return true;
}

bool MusicWorkflow::moveTrack(int direction) {
    const auto& playlists = musicPlaylists();
    if (currentPlaylist_ < 0 ||
        currentPlaylist_ >= static_cast<int>(playlists.size()))
        return false;

    const auto& tracks =
        playlists[static_cast<std::size_t>(currentPlaylist_)].tracks;
    if (tracks.empty() || currentTrack_ < 0 ||
        currentTrack_ >= static_cast<int>(tracks.size()))
        return false;

    if (playbackOrder_.empty() || playbackOrderCursor_ < 0 ||
        playbackOrderCursor_ >= static_cast<int>(playbackOrder_.size()))
        buildOrder(currentPlaylist_, currentTrack_);
    if (playbackOrder_.empty()) return false;

    int next = playbackOrderCursor_ + (direction < 0 ? -1 : 1);
    if (next < 0 || next >= static_cast<int>(playbackOrder_.size())) {
        if (storyMode()) return false;
        next = next < 0 ? static_cast<int>(playbackOrder_.size()) - 1 : 0;
    }
    return playTrack(currentPlaylist_,
                     playbackOrder_[static_cast<std::size_t>(next)]);
}

bool MusicWorkflow::previousTrack() { return moveTrack(-1); }
bool MusicWorkflow::nextTrack() { return moveTrack(1); }

bool MusicWorkflow::advanceIfFinished() {
    if (currentTrack_ < 0 || musicPaused() || musicPlaying())
        return false;

    if (storyMode() && !musicEndedNaturally()) {
        (void)checkpointProgress();
        clearPlayback();
        return false;
    }

    if (storyMode() && playbackOrderCursor_ >= 0 &&
        playbackOrderCursor_ + 1 >= static_cast<int>(playbackOrder_.size())) {
        clearStoryProgress(currentPlaylist_);
        clearPlayback();
        return false;
    }

    if (!moveTrack(1)) {
        if (!storyMode()) clearResumeBookmark(currentPlaylist_);
        clearPlayback();
        return false;
    }
    return true;
}

bool MusicWorkflow::togglePause() {
    if (musicPaused()) {
        if (!storyMode()) return resumeMusic();
        if (restartChangedStoryTrack()) return true;
        if (!storyMode()) return false;

        StoryProgress saved;
        bool pending = storyRewindPending_;
        double position = playbackState_.hasPosition
            ? playbackState_.positionSeconds : 0.0;
        if (storyProgress_.load(currentPlaylist()->path, saved) &&
            storyProgress_.matchesCurrentFile(saved) &&
            saved.trackPath == currentPath_) {
            position = saved.positionSeconds;
            pending = saved.rewindPending;
        }

        double target = position;
        if (!pending && position > 0.0) {
            target = std::max(0.0, position - 10.0);
            pending = true;
            if (!saveStoryProgress(target, true)) {
                // Keep the live position when storage cannot make the rewind
                // marker durable; a later resume must not rewind twice.
                target = position;
                pending = storyRewindPending_;
            }
        }
        const double livePosition = playbackState_.hasPosition
            ? playbackState_.positionSeconds : position;
        if (std::abs(target - livePosition) > 0.01 &&
            !seekMusic(target))
            return false;
        if (!resumeMusic()) return false;
        playbackState_.positionSeconds = target;
        playbackState_.hasPosition = true;
        storyRewindPending_ = false;
        storyRewindTarget_ = target;
        (void)saveStoryProgress(target, false);
        return true;
    }

    if (storyMode()) (void)checkpointProgress();
    return pauseMusic();
}

bool MusicWorkflow::updatePlaybackState() {
    MusicPlaybackState next;
    if (!queryMusicPlaybackState(next)) return false;
    playbackState_ = next;
    return true;
}

bool MusicWorkflow::checkpointProgress() {
    if (!storyMode() || currentPlaylist_ < 0 || currentPath_.empty())
        return false;
    if (restartChangedStoryTrack()) return false;
    (void)queryMusicPlaybackState(playbackState_, true);
    if (!playbackState_.hasPosition) return false;

    bool pending = storyRewindPending_ &&
        playbackState_.positionSeconds <= storyRewindTarget_ + 0.5;
    if (storyRewindPending_ && !pending)
        storyRewindPending_ = false;
    return saveStoryProgress(playbackState_.positionSeconds, pending);
}

bool MusicWorkflow::seekRelative(double seconds) {
    if (!storyMode() || !std::isfinite(seconds)) return false;
    if (restartChangedStoryTrack()) return false;
    if (!playbackState_.hasPosition) (void)updatePlaybackState();
    if (!playbackState_.hasPosition)
        return false;

    double target = std::max(0.0, playbackState_.positionSeconds + seconds);
    if (playbackState_.hasDuration)
        target = std::min(target, playbackState_.durationSeconds);
    if (!seekMusic(target)) return false;

    playbackState_.positionSeconds = target;
    playbackState_.hasPosition = true;
    if (storyRewindPending_ && target > storyRewindTarget_ + 0.5)
        storyRewindPending_ = false;
    return saveStoryProgress(target, storyRewindPending_);
}

void MusicWorkflow::setLegacyPlaybackDefaults(bool shuffle) {
    legacyShuffle_ = shuffle;
}

bool MusicWorkflow::toggleShuffle() {
    if (!currentPlaylist() || storyMode()) return false;
    shuffle_ = !shuffle_;
    if (!savePlaybackOptions()) {
        shuffle_ = !shuffle_;
        return false;
    }
    if (currentTrack_ >= 0) buildOrder(currentPlaylist_, currentTrack_);
    return true;
}

void MusicWorkflow::stop() {
    if (currentPlaylist_ >= 0 && !currentPath_.empty()) {
        if (storyMode()) {
            (void)checkpointProgress();
        } else {
            (void)queryMusicPlaybackState(playbackState_, true);
        }
        if (!storyMode() && playbackState_.hasPosition) {
            const auto& playlists = musicPlaylists();
            if (currentPlaylist_ < static_cast<int>(playlists.size()))
                (void)writeBookmark(
                    playlists[static_cast<std::size_t>(currentPlaylist_)],
                    currentPath_, playbackState_.positionSeconds);
        }
    }
    stopMusic();
    clearPlayback();
}

void MusicWorkflow::clearPlayback() {
    currentPlaylist_ = -1;
    currentTrack_ = -1;
    currentPath_.clear();
    playbackOrder_.clear();
    playbackOrderCursor_ = -1;
    playbackState_ = {};
    storyTrackIdentity_ = {};
    storyRewindPending_ = false;
    storyRewindTarget_ = 0.0;
}

const KiddosMusicPlaylist* MusicWorkflow::currentPlaylist() const {
    const auto& playlists = musicPlaylists();
    if (currentPlaylist_ < 0 ||
        currentPlaylist_ >= static_cast<int>(playlists.size()))
        return nullptr;
    return &playlists[static_cast<std::size_t>(currentPlaylist_)];
}

const MusicTrack* MusicWorkflow::currentTrack() const {
    const auto* playlist = currentPlaylist();
    if (!playlist || currentTrack_ < 0 ||
        currentTrack_ >= static_cast<int>(playlist->tracks.size()))
        return nullptr;
    return &playlist->tracks[static_cast<std::size_t>(currentTrack_)];
}

void MusicWorkflow::clearResumeBookmark(int playlistIndex) const {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(playlists.size()))
        return;
    std::error_code error;
    fs::remove(bookmarkPath(playlists[static_cast<std::size_t>(playlistIndex)]),
                error);
}

bool MusicWorkflow::saveStoryProgress(double positionSeconds,
                                      bool rewindPending) {
    const auto* playlist = currentPlaylist();
    if (!playlist || playlist->playbackMode != MusicPlaybackMode::Story ||
        currentPath_.empty())
        return false;
    if (!storyProgress_.matchesCurrentFile(currentPath_, storyTrackIdentity_)) {
        clearStoryProgress(currentPlaylist_);
        return false;
    }
    return storyProgress_.save(playlist->path, currentPath_, positionSeconds,
                               rewindPending);
}

void MusicWorkflow::clearStoryProgress(int playlistIndex) const {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(playlists.size()))
        return;
    (void)storyProgress_.clear(
        playlists[static_cast<std::size_t>(playlistIndex)].path);
}

bool MusicWorkflow::restartChangedStoryTrack() {
    if (!storyMode() || storyProgress_.matchesCurrentFile(
            currentPath_, storyTrackIdentity_))
        return false;

    const int playlistIndex = currentPlaylist_;
    const int trackIndex = currentTrack_;
    clearStoryProgress(playlistIndex);
    stopMusic();
    clearPlayback();

    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(playlists.size()) ||
        trackIndex < 0 || trackIndex >= static_cast<int>(
            playlists[static_cast<std::size_t>(playlistIndex)].tracks.size()))
        return false;
    return startTrack(playlistIndex, trackIndex, 0.0, true);
}

bool MusicWorkflow::loadPlaybackOptions(int playlistIndex,
                                        bool& shuffle) const {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(playlists.size()))
        return false;
    std::ifstream input(optionsPath(
        playlists[static_cast<std::size_t>(playlistIndex)]));
    std::string magic;
    char loadedShuffle = '\0';
    if (!std::getline(input, magic) ||
        (magic != "KIDDOS_MUSIC_OPTIONS_V1" &&
         magic != "KIDDOS_MUSIC_OPTIONS_V2") ||
        !(input >> loadedShuffle) ||
        (loadedShuffle != '0' && loadedShuffle != '1')) {
        shuffle = legacyShuffle_;
        return false;
    }
    if (magic == "KIDDOS_MUSIC_OPTIONS_V1") {
        char ignoredLegacyRepeat = '\0';
        if (!(input >> ignoredLegacyRepeat) ||
            (ignoredLegacyRepeat != '0' && ignoredLegacyRepeat != '1')) {
            shuffle = legacyShuffle_;
            return false;
        }
        const fs::path legacyPath = optionsPath(
            playlists[static_cast<std::size_t>(playlistIndex)]);
        fs::path backup = legacyPath;
        backup += ".pre-v2";
        std::error_code backupError;
        if (!fs::exists(backup, backupError) && !backupError)
            fs::copy_file(legacyPath, backup,
                          fs::copy_options::none, backupError);
        if (backupError ||
            !writePlaybackOptions(legacyPath, loadedShuffle == '1')) {
            std::fprintf(stderr,
                "Could not migrate legacy music options for playlist: %s\n",
                playlists[static_cast<std::size_t>(playlistIndex)].title.c_str());
        }
    }
    shuffle = loadedShuffle == '1';
    return true;
}

bool MusicWorkflow::savePlaybackOptions() const {
    const auto* playlist = currentPlaylist();
    if (!playlist) return false;
    return writePlaybackOptions(optionsPath(*playlist), shuffle_);
}

bool MusicWorkflow::buildOrder(int playlistIndex, int firstTrack) {
    const auto& playlists = musicPlaylists();
    if (playlistIndex < 0 || playlistIndex >= static_cast<int>(playlists.size()))
        return false;
    const int count = static_cast<int>(
        playlists[static_cast<std::size_t>(playlistIndex)].tracks.size());
    if (count <= 0 || firstTrack < 0 || firstTrack >= count) return false;

    std::vector<int> order;
    order.reserve(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index) order.push_back(index);
    const bool useShuffle =
        playlists[static_cast<std::size_t>(playlistIndex)].playbackMode !=
            MusicPlaybackMode::Story && shuffle_;
    if (useShuffle && count > 1) {
        std::mt19937 generator(std::random_device{}());
        std::shuffle(order.begin(), order.end(), generator);
        const auto selected = std::find(order.begin(), order.end(), firstTrack);
        if (selected != order.end()) order.erase(selected);
        order.insert(order.begin(), firstTrack);
    } else {
        const auto selected = std::find(order.begin(), order.end(), firstTrack);
        std::rotate(order.begin(), selected, order.end());
    }
    playbackOrder_ = std::move(order);
    playbackOrderCursor_ = 0;
    return true;
}

bool MusicWorkflow::playing() const { return musicPlaying(); }
bool MusicWorkflow::paused() const { return musicPaused(); }

bool MusicWorkflow::shuffleEnabled() const {
    return storyMode() ? false : shuffle_;
}

bool MusicWorkflow::storyMode() const {
    const auto* playlist = currentPlaylist();
    return playlist && playlist->playbackMode == MusicPlaybackMode::Story;
}

} // namespace KiddosServices
