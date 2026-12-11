// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MediaDisplayProfileStore.hpp"

#include <cerrno>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <sys/file.h>
#include <unistd.h>

namespace KiddosServices {
namespace {

using Profiles = std::map<std::string, KiddosDisplay::Scaling>;

bool parseScaling(const std::string& value, KiddosDisplay::Scaling& scaling) {
    if (value == "fit") scaling = KiddosDisplay::Scaling::Fit;
    else if (value == "stretch") scaling = KiddosDisplay::Scaling::Stretch;
    else return false;
    return true;
}

const char* scalingToken(KiddosDisplay::Scaling scaling) {
    return scaling == KiddosDisplay::Scaling::Stretch ? "stretch" : "fit";
}

Profiles defaults() {
    return {{"movies", KiddosDisplay::Scaling::Fit},
            {"tvshows", KiddosDisplay::Scaling::Fit}};
}

bool loadProfiles(const std::filesystem::path& path, Profiles& profiles) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        if (error) return false;
        profiles = defaults();
        return true;
    }

    const std::string lockPath = path.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                          0600);
    if (lock < 0 || flock(lock, LOCK_SH) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }
    std::ifstream input(path);
    std::string magic;
    bool ok = static_cast<bool>(std::getline(input, magic)) &&
              magic == "KIDDOS_MEDIA_DISPLAY_PROFILES_V1";
    Profiles loaded;
    std::string record;
    while (ok && input >> record) {
        std::string category;
        std::string token;
        KiddosDisplay::Scaling scaling;
        if (record != "category" ||
            !(input >> std::quoted(category) >> std::quoted(token)) ||
            !MediaDisplayProfileStore::supportedCategory(category) ||
            !parseScaling(token, scaling) ||
            !loaded.emplace(category, scaling).second) {
            ok = false;
            break;
        }
    }
    ok = ok && input.eof() && loaded.size() == 2 &&
         loaded.count("movies") == 1 && loaded.count("tvshows") == 1;
    (void)flock(lock, LOCK_UN);
    close(lock);
    if (ok) profiles = std::move(loaded);
    return ok;
}

bool writeAll(int fd, const std::string& contents) {
    std::size_t offset = 0;
    while (offset < contents.size()) {
        const ssize_t count = write(fd, contents.data() + offset,
                                    contents.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        offset += static_cast<std::size_t>(count);
    }
    return true;
}

bool saveProfiles(const std::filesystem::path& path,
                  const Profiles& profiles) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    const std::string lockPath = path.string() + ".lock";
    const int lock = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                          0600);
    if (lock < 0 || flock(lock, LOCK_EX) != 0) {
        if (lock >= 0) close(lock);
        return false;
    }

    std::ostringstream output;
    output << "KIDDOS_MEDIA_DISPLAY_PROFILES_V1\n";
    for (const auto* category : {"movies", "tvshows"}) {
        const auto found = profiles.find(category);
        if (found == profiles.end()) {
            (void)flock(lock, LOCK_UN);
            close(lock);
            return false;
        }
        output << "category " << std::quoted(category) << ' '
               << std::quoted(scalingToken(found->second)) << '\n';
    }

    const std::string temporary = path.string() + ".tmp." +
                                  std::to_string(getpid());
    const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                        O_CLOEXEC, 0600);
    bool ok = fd >= 0;
    if (ok) {
        ok = writeAll(fd, output.str()) && fsync(fd) == 0;
        if (close(fd) != 0) ok = false;
    }
    if (ok && rename(temporary.c_str(), path.c_str()) != 0) ok = false;
    if (ok) {
        const int directory = open(path.parent_path().c_str(),
            O_RDONLY | O_CLOEXEC | O_DIRECTORY);
        if (directory < 0 || fsync(directory) != 0) ok = false;
        if (directory >= 0) close(directory);
    }
    if (!ok) (void)unlink(temporary.c_str());
    (void)flock(lock, LOCK_UN);
    close(lock);
    return ok;
}

} // namespace

bool MediaDisplayProfileStore::supportedCategory(
    const std::string& category) {
    return category == "movies" || category == "tvshows";
}

bool MediaDisplayProfileStore::scalingForCategory(
    const std::string& category, KiddosDisplay::Scaling& scaling) const {
    if (!supportedCategory(category)) return false;
    Profiles profiles;
    if (!loadProfiles(path_, profiles)) return false;
    const auto found = profiles.find(category);
    if (found == profiles.end()) return false;
    scaling = found->second;
    return true;
}

bool MediaDisplayProfileStore::setScalingForCategory(
    const std::string& category, KiddosDisplay::Scaling scaling) const {
    if (!supportedCategory(category) ||
        (scaling != KiddosDisplay::Scaling::Fit &&
         scaling != KiddosDisplay::Scaling::Stretch))
        return false;
    Profiles profiles;
    if (!loadProfiles(path_, profiles)) return false;
    profiles[category] = scaling;
    return saveProfiles(path_, profiles);
}

} // namespace KiddosServices
