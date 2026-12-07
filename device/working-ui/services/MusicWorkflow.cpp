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
            buildOrder(currentPlaylist_, currentTrack_);
            updatePlaybackState();
            return true;
        }
    }

    currentPlaylist_ = -1;
    currentTrack_ = -1;
    playbackOrder_.clear();
    playbackOrderCursor_ = -1;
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

    // V1 checkpoints already store one last-listening-session record per
    // playlist (track path plus position). Keep reading that format, but apply
    // it only when a playlist session is reopened.
    int trackIndex = 0;
    double startPosition = 0.0;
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

    const auto& selectedTrack = playlist.tracks[static_cast<std::size_t>(trackIndex)];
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

    if (!moveTrack(1)) {
        clearResumeBookmark(currentPlaylist_);
        clearPlayback();
        return false;
    }
    return true;
}

bool MusicWorkflow::togglePause() {
    if (musicPaused()) return resumeMusic();
    return pauseMusic();
}

bool MusicWorkflow::updatePlaybackState() {
    MusicPlaybackState next;
    if (!queryMusicPlaybackState(next)) return false;
    playbackState_ = next;
    return true;
}

void MusicWorkflow::setLegacyPlaybackDefaults(bool shuffle) {
    legacyShuffle_ = shuffle;
}

bool MusicWorkflow::toggleShuffle() {
    if (!currentPlaylist()) return false;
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
        updatePlaybackState();
        if (playbackState_.hasPosition) {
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
    if (shuffle_ && count > 1) {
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

} // namespace KiddosServices
