// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "StoryProgressStore.hpp"

#include <cmath>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace KiddosServices {
namespace fs = std::filesystem;
namespace {

constexpr double kMaximumPositionSeconds = 86400.0;

std::string stableId(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char character : value) {
        hash ^= character;
        hash *= 1099511628211ULL;
    }
    std::ostringstream output;
    output << std::hex << std::setw(16) << std::setfill('0') << hash;
    return output.str();
}

bool currentIdentity(const std::string& path, StoryFileIdentity& identity) {
    struct stat status {};
    if (path.empty() || ::stat(path.c_str(), &status) != 0 ||
        !S_ISREG(status.st_mode) || status.st_size < 0)
        return false;
    identity.device = static_cast<std::uint64_t>(status.st_dev);
    identity.inode = static_cast<std::uint64_t>(status.st_ino);
    identity.size = static_cast<std::uint64_t>(status.st_size);
    identity.modifiedSeconds = status.st_mtim.tv_sec;
    identity.modifiedNanoseconds = status.st_mtim.tv_nsec;
    identity.changedSeconds = status.st_ctim.tv_sec;
    identity.changedNanoseconds = status.st_ctim.tv_nsec;
    return true;
}

bool sameIdentity(const StoryFileIdentity& left,
                  const StoryFileIdentity& right) {
    return left.device == right.device && left.inode == right.inode &&
        left.size == right.size &&
        left.modifiedSeconds == right.modifiedSeconds &&
        left.modifiedNanoseconds == right.modifiedNanoseconds &&
        left.changedSeconds == right.changedSeconds &&
        left.changedNanoseconds == right.changedNanoseconds;
}

bool writeAll(int descriptor, const std::string& content) {
    std::size_t written = 0;
    while (written < content.size()) {
        const ssize_t count = ::write(descriptor, content.data() + written,
                                      content.size() - written);
        if (count < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (count == 0) return false;
        written += static_cast<std::size_t>(count);
    }
    return true;
}

bool atomicWrite(const fs::path& target, const std::string& content) {
    std::error_code error;
    fs::create_directories(target.parent_path(), error);
    if (error) return false;
    (void)::chmod(target.parent_path().c_str(), 0700);

    fs::path temporary = target;
    temporary += ".tmp." + std::to_string(static_cast<long long>(::getpid()));
    const int descriptor = ::open(temporary.c_str(),
        O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (descriptor < 0) return false;

    bool success = writeAll(descriptor, content) && ::fsync(descriptor) == 0;
    if (::close(descriptor) != 0) success = false;
    if (!success || ::rename(temporary.c_str(), target.c_str()) != 0) {
        (void)::unlink(temporary.c_str());
        return false;
    }

    const int directory = ::open(target.parent_path().c_str(),
                                 O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) return false;
    success = ::fsync(directory) == 0;
    (void)::close(directory);
    return success;
}

} // namespace

StoryProgressStore::StoryProgressStore(fs::path directory)
    : directory_(std::move(directory)) {
    if (!directory_.empty()) return;
    const char* overridePath = std::getenv("KIDDOS_MUSIC_STATE_DIR");
    directory_ = overridePath && *overridePath
        ? fs::path(overridePath) : fs::path("/storage/.config/kiddos/music-state");
}

fs::path StoryProgressStore::pathForPlaylist(
    const std::string& playlistPath) const {
    return directory_ / (stableId(playlistPath) + ".story");
}

bool StoryProgressStore::load(const std::string& playlistPath,
                              StoryProgress& progress) const {
    std::ifstream input(pathForPlaylist(playlistPath));
    std::string magic;
    StoryProgress loaded;
    int pending = -1;
    if (!std::getline(input, magic) || magic != "KIDDOS_STORY_PROGRESS_V1" ||
        !(input >> std::quoted(loaded.playlistPath) >>
          std::quoted(loaded.trackPath) >> loaded.positionSeconds >>
          loaded.fileIdentity.device >> loaded.fileIdentity.inode >>
          loaded.fileIdentity.size >> loaded.fileIdentity.modifiedSeconds >>
          loaded.fileIdentity.modifiedNanoseconds >>
          loaded.fileIdentity.changedSeconds >>
          loaded.fileIdentity.changedNanoseconds >> pending) ||
        loaded.playlistPath != playlistPath || loaded.trackPath.empty() ||
        !std::isfinite(loaded.positionSeconds) ||
        loaded.positionSeconds < 0.0 ||
        loaded.positionSeconds > kMaximumPositionSeconds ||
        (pending != 0 && pending != 1))
        return false;
    std::string trailing;
    if (input >> trailing) return false;
    loaded.rewindPending = pending == 1;
    progress = std::move(loaded);
    return true;
}

bool StoryProgressStore::save(const std::string& playlistPath,
                              const std::string& trackPath,
                              double positionSeconds,
                              bool rewindPending) const {
    if (playlistPath.empty() || trackPath.empty() ||
        !std::isfinite(positionSeconds) || positionSeconds < 0.0 ||
        positionSeconds > kMaximumPositionSeconds)
        return false;

    StoryFileIdentity identity;
    if (!currentIdentity(trackPath, identity)) return false;

    std::ostringstream output;
    output << "KIDDOS_STORY_PROGRESS_V1\n"
           << std::quoted(playlistPath) << ' ' << std::quoted(trackPath) << ' '
           << std::fixed << std::setprecision(3) << positionSeconds << ' '
           << identity.device << ' ' << identity.inode << ' ' << identity.size
           << ' ' << identity.modifiedSeconds << ' '
           << identity.modifiedNanoseconds << ' ' << identity.changedSeconds
           << ' ' << identity.changedNanoseconds << ' '
           << (rewindPending ? 1 : 0) << '\n';
    return atomicWrite(pathForPlaylist(playlistPath), output.str());
}

bool StoryProgressStore::clear(const std::string& playlistPath) const {
    if (playlistPath.empty()) return false;
    std::error_code error;
    const fs::path target = pathForPlaylist(playlistPath);
    const bool removed = fs::remove(target, error);
    if (error) return false;
    if (!removed) return !fs::exists(target, error) && !error;

    const int directory = ::open(target.parent_path().c_str(),
                                 O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) return false;
    const bool durable = ::fsync(directory) == 0;
    (void)::close(directory);
    return durable;
}

bool StoryProgressStore::identifyFile(
    const std::string& trackPath, StoryFileIdentity& identity) const {
    return currentIdentity(trackPath, identity);
}

bool StoryProgressStore::matchesCurrentFile(
    const std::string& trackPath,
    const StoryFileIdentity& identity) const {
    StoryFileIdentity current;
    return currentIdentity(trackPath, current) && sameIdentity(identity, current);
}

bool StoryProgressStore::matchesCurrentFile(
    const StoryProgress& progress) const {
    return matchesCurrentFile(progress.trackPath, progress.fileIdentity);
}

} // namespace KiddosServices
