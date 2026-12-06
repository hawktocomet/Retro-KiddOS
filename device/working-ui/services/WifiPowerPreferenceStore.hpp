// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

class WifiPowerPreferenceStore {
public:
    explicit WifiPowerPreferenceStore(std::filesystem::path path =
        "/storage/.config/kiddos/wifi-enabled.conf")
        : path_(std::move(path)) {}

    bool load(bool& enabled, bool& configured) const {
        std::error_code error;
        const bool exists = std::filesystem::exists(path_, error);
        if (error) return false;
        if (!exists) {
            configured = false;
            return true;
        }
        const int lock = lockFile(LOCK_SH);
        if (lock < 0) return false;
        const bool stillExists = std::filesystem::exists(path_, error);
        if (error) { unlock(lock); return false; }
        if (!stillExists) {
            configured = false;
            unlock(lock);
            return true;
        }
        std::ifstream input(path_);
        std::string value;
        std::string extra;
        const bool valid = static_cast<bool>(std::getline(input, value)) &&
            (value == "wifi-enabled=0" || value == "wifi-enabled=1") &&
            !std::getline(input, extra) && input.eof();
        unlock(lock);
        if (!valid) return false;
        enabled = value == "wifi-enabled=1";
        configured = true;
        return true;
    }

    bool save(bool enabled) const {
        std::error_code error;
        std::filesystem::create_directories(path_.parent_path(), error);
        if (error) return false;
        const int lock = lockFile(LOCK_EX);
        if (lock < 0) return false;
        const std::string temporary = path_.string() + ".tmp." +
                                      std::to_string(getpid());
        const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                            O_CLOEXEC, 0600);
        if (fd < 0) { unlock(lock); return false; }
        const std::string contents = enabled ? "wifi-enabled=1\n"
                                            : "wifi-enabled=0\n";
        std::size_t offset = 0;
        bool ok = true;
        while (offset < contents.size()) {
            const ssize_t count = write(fd, contents.data() + offset,
                                        contents.size() - offset);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) { ok = false; break; }
            offset += static_cast<std::size_t>(count);
        }
        if (ok && fsync(fd) != 0) ok = false;
        if (close(fd) != 0) ok = false;
        if (ok && rename(temporary.c_str(), path_.c_str()) != 0) ok = false;
        if (ok) {
            const int directory = open(path_.parent_path().c_str(),
                O_RDONLY | O_CLOEXEC | O_DIRECTORY);
            if (directory < 0 || fsync(directory) != 0) ok = false;
            if (directory >= 0) close(directory);
        }
        if (!ok) (void)unlink(temporary.c_str());
        unlock(lock);
        return ok;
    }

private:
    std::filesystem::path path_;

    int lockFile(int operation) const {
        const std::string lockPath = path_.string() + ".lock";
        const int fd = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                            0600);
        if (fd < 0) return -1;
        if (flock(fd, operation) != 0) { close(fd); return -1; }
        return fd;
    }
    static void unlock(int fd) { (void)flock(fd, LOCK_UN); close(fd); }
};
