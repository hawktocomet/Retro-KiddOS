// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "BrightnessPolicy.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace kiddos {

class BrightnessSettingsStore {
public:
    explicit BrightnessSettingsStore(std::string path =
        "/storage/.config/kiddos/brightness.conf")
        : path_(std::move(path)) {}

    bool loadOrInitialize(int hardwareValue, int hardwareMaximum,
                          bool persist, int& percent,
                          bool& normalizedLegacyValue) const {
        if (!persist) {
            int stored = 0;
            bool canonical = false;
            if (loadUnlocked(stored, canonical)) {
                percent = normalizeBrightness(stored);
                normalizedLegacyValue = !canonical || percent != stored;
                return true;
            }
            if (access(path_.c_str(), F_OK) == 0)
                return false;
            percent = hardwareBrightnessToPercent(hardwareValue,
                                                  hardwareMaximum);
            normalizedLegacyValue = true;
            return true;
        }

        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;

        int stored = 0;
        bool canonical = false;
        if (loadUnlocked(stored, canonical)) {
            percent = normalizeBrightness(stored);
            normalizedLegacyValue = !canonical || percent != stored;
            const bool result =
                !persist || !normalizedLegacyValue || writeUnlocked(percent);
            unlockFile(lock);
            return result;
        }

        if (access(path_.c_str(), F_OK) == 0) {
            unlockFile(lock);
            return false;
        }

        percent = hardwareBrightnessToPercent(hardwareValue,
                                              hardwareMaximum);
        normalizedLegacyValue = true;
        const bool result = !persist || writeUnlocked(percent);
        unlockFile(lock);
        return result;
    }

    bool save(int percent) const {
        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;
        const bool result = writeUnlocked(normalizeBrightness(percent));
        unlockFile(lock);
        return result;
    }

private:
    std::string path_;

    int lockFile(int operation) const {
        const std::string lockPath = path_ + ".lock";
        const int fd = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                            0600);
        if (fd < 0)
            return -1;
        if (flock(fd, operation) != 0) {
            close(fd);
            return -1;
        }
        return fd;
    }

    static void unlockFile(int fd) {
        (void)flock(fd, LOCK_UN);
        close(fd);
    }

    bool loadUnlocked(int& percent, bool& canonical) const {
        std::ifstream input(path_);
        if (!input)
            return false;

        bool sawVersion = false;
        bool sawValue = false;
        bool legacyKey = false;
        int value = 0;
        std::string line;
        while (std::getline(input, line)) {
            if (line.empty())
                continue;
            const std::size_t equals = line.find('=');
            if (equals == std::string::npos) {
                if (sawVersion || sawValue)
                    return false;
                if (!parseInteger(line, value))
                    return false;
                sawValue = true;
                legacyKey = true;
                continue;
            }

            const std::string key = line.substr(0, equals);
            const std::string content = line.substr(equals + 1);
            if (key == "version") {
                int version = 0;
                if (sawVersion || !parseInteger(content, version) ||
                    version != 1)
                    return false;
                sawVersion = true;
            } else if (key == "percent" || key == "brightness") {
                if (sawValue || !parseInteger(content, value))
                    return false;
                sawValue = true;
                legacyKey = key == "brightness";
            }
        }
        if (!input.eof() || !sawValue)
            return false;

        percent = value;
        canonical = sawVersion && !legacyKey &&
                    value >= kBrightnessMinimumPercent &&
                    value <= kBrightnessMaximumPercent &&
                    value % kBrightnessStepPercent == 0;
        return true;
    }

    static bool parseInteger(const std::string& text, int& value) {
        char* end = nullptr;
        errno = 0;
        const long parsed = std::strtol(text.c_str(), &end, 10);
        if (errno != 0 || end == text.c_str() || *end != '\0' ||
            parsed < -100000 || parsed > 100000)
            return false;
        value = static_cast<int>(parsed);
        return true;
    }

    bool writeUnlocked(int percent) const {
        percent = normalizeBrightness(percent);
        const std::string temporary = path_ + ".tmp." +
                                      std::to_string(getpid());
        int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                      O_CLOEXEC, 0600);
        if (fd < 0 && errno == EEXIST) {
            (void)unlink(temporary.c_str());
            fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                      O_CLOEXEC, 0600);
        }
        if (fd < 0)
            return false;

        const std::string contents = "version=1\npercent=" +
                                     std::to_string(percent) + "\n";
        std::size_t offset = 0;
        bool success = true;
        while (offset < contents.size()) {
            const ssize_t count = write(fd, contents.data() + offset,
                                        contents.size() - offset);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0) {
                success = false;
                break;
            }
            offset += static_cast<std::size_t>(count);
        }
        if (success && fsync(fd) != 0)
            success = false;
        if (close(fd) != 0)
            success = false;
        if (!success || rename(temporary.c_str(), path_.c_str()) != 0) {
            (void)unlink(temporary.c_str());
            return false;
        }

        const std::size_t slash = path_.find_last_of('/');
        const std::string directory = slash == std::string::npos
            ? "." : (slash == 0 ? "/" : path_.substr(0, slash));
        const int directoryFd = open(directory.c_str(), O_RDONLY | O_CLOEXEC |
                                      O_DIRECTORY);
        if (directoryFd < 0)
            return false;
        const bool directorySynced = fsync(directoryFd) == 0;
        close(directoryFd);
        return directorySynced;
    }
};

}  // namespace kiddos
