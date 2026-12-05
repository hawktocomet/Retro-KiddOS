// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "AudioPolicy.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace KiddosAudio {

class SettingsStore {
public:
    explicit SettingsStore(std::string path =
        "/storage/.config/kiddos/audio.conf") : path_(std::move(path)) {}

    bool load(Settings& settings) const {
        const int lock = lockFile(LOCK_SH);
        if (lock < 0)
            return false;
        const bool result = loadUnlocked(settings);
        unlockFile(lock);
        return result;
    }

    bool ensure(Settings& settings) const {
        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;
        if (loadUnlocked(settings)) {
            normalize(settings);
            unlockFile(lock);
            return true;
        }
        if (access(path_.c_str(), F_OK) == 0) {
            unlockFile(lock);
            return false;
        }
        normalize(settings);
        const bool result = writeUnlocked(settings);
        unlockFile(lock);
        return result;
    }

    bool save(const Settings& settings) const {
        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;
        Settings normalized = settings;
        normalize(normalized);
        const bool result = writeUnlocked(normalized);
        unlockFile(lock);
        return result;
    }

    bool setMaximum(int maximum, Settings& updated) const {
        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;
        if (!loadOrDefaultUnlocked(updated)) {
            unlockFile(lock);
            return false;
        }
        KiddosAudio::setMaximum(updated, maximum);
        const bool result = writeUnlocked(updated);
        unlockFile(lock);
        return result;
    }

    bool saveRuntimeState(int volume, bool muted, Settings& updated) const {
        const int lock = lockFile(LOCK_EX);
        if (lock < 0)
            return false;
        if (!loadOrDefaultUnlocked(updated)) {
            unlockFile(lock);
            return false;
        }
        updated.volume = volume;
        updated.muted = muted;
        normalize(updated);
        const bool result = writeUnlocked(updated);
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

    bool loadUnlocked(Settings& settings) const {
        std::ifstream input(path_);
        if (!input)
            return false;

        Settings parsed{};
        std::string line;
        bool sawAny = false;
        while (std::getline(input, line)) {
            const std::size_t equals = line.find('=');
            if (equals == std::string::npos)
                continue;
            const std::string key = line.substr(0, equals);
            const std::string value = line.substr(equals + 1);
            char* end = nullptr;
            if (key == "volume" || key == "maximum") {
                const long number = std::strtol(value.c_str(), &end, 10);
                if (end == value.c_str() || *end != '\0')
                    return false;
                if (key == "volume") parsed.volume = static_cast<int>(number);
                else parsed.maximum = static_cast<int>(number);
                sawAny = true;
            } else if (key == "muted") {
                if (value == "true" || value == "1") parsed.muted = true;
                else if (value == "false" || value == "0") parsed.muted = false;
                else return false;
                sawAny = true;
            }
        }
        if (!input.eof() || !sawAny)
            return false;
        normalize(parsed);
        settings = parsed;
        return true;
    }

    bool loadOrDefaultUnlocked(Settings& settings) const {
        if (loadUnlocked(settings))
            return true;
        if (access(path_.c_str(), F_OK) == 0)
            return false;
        settings = Settings{};
        return true;
    }

    bool writeUnlocked(const Settings& source) const {
        Settings settings = source;
        normalize(settings);
        const std::string temporary = path_ + ".tmp." +
                                      std::to_string(getpid());
        const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                            O_CLOEXEC, 0600);
        if (fd < 0) {
            if (errno == EEXIST)
                (void)unlink(temporary.c_str());
            return false;
        }

        const std::string contents =
            "version=1\nvolume=" + std::to_string(settings.volume) +
            "\nmaximum=" + std::to_string(settings.maximum) +
            "\nmuted=" + (settings.muted ? "true\n" : "false\n");
        std::size_t offset = 0;
        while (offset < contents.size()) {
            const ssize_t count = write(fd, contents.data() + offset,
                                        contents.size() - offset);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0) {
                close(fd);
                (void)unlink(temporary.c_str());
                return false;
            }
            offset += static_cast<std::size_t>(count);
        }
        const bool synced = fsync(fd) == 0;
        close(fd);
        if (!synced || rename(temporary.c_str(), path_.c_str()) != 0) {
            (void)unlink(temporary.c_str());
            return false;
        }
        return true;
    }
};

}  // namespace KiddosAudio
