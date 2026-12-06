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

class ThemeSettingsStore {
public:
    explicit ThemeSettingsStore(std::filesystem::path path =
        "/storage/.config/kiddos/theme.conf") : path_(std::move(path)) {}

    bool load(int& theme) const {
        int lock = lockFile(LOCK_SH);
        if (lock < 0) return false;
        std::ifstream in(path_);
        std::string line;
        bool version = false;
        bool value = false;
        int loaded = 0;
        while (std::getline(in, line)) {
            if (line == "version=1") {
                if (version) { unlock(lock); return false; }
                version = true;
            } else if (line.rfind("theme=", 0) == 0) {
                if (value) { unlock(lock); return false; }
                const std::string name = line.substr(6);
                static const char* names[] = {
                    "Blue", "Purple", "Green", "Pink", "Red", "Orange",
                    "Teal", "Graphite"
                };
                bool found = false;
                for (int i = 0; i < 8; ++i) {
                    if (name == names[i]) { loaded = i; found = true; break; }
                }
                if (!found) { unlock(lock); return false; }
                value = true;
            } else if (!line.empty()) {
                unlock(lock);
                return false;
            }
        }
        const bool ok = in.eof() && version && value;
        unlock(lock);
        if (ok) theme = loaded;
        return ok;
    }

    bool loadOrDefault(int& theme) const {
        if (load(theme)) return true;
        std::error_code ec;
        if (std::filesystem::exists(path_, ec) || ec) return false;
        theme = 0;
        return true;
    }

    bool save(int theme) const {
        if (theme < 0 || theme > 7) return false;
        std::error_code ec;
        std::filesystem::create_directories(path_.parent_path(), ec);
        if (ec) return false;
        int lock = lockFile(LOCK_EX);
        if (lock < 0) return false;
        static const char* names[] = {
            "Blue", "Purple", "Green", "Pink", "Red", "Orange", "Teal",
            "Graphite"
        };
        const std::string temporary = path_.string() + ".tmp." +
                                      std::to_string(getpid());
        const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                            O_CLOEXEC, 0600);
        if (fd < 0) { unlock(lock); return false; }
        const std::string contents = std::string("version=1\ntheme=") +
                                     names[theme] + "\n";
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
        if (!ok) (void)unlink(temporary.c_str());
        if (ok) {
            const int dir = open(path_.parent_path().c_str(),
                O_RDONLY | O_CLOEXEC | O_DIRECTORY);
            if (dir < 0 || fsync(dir) != 0) ok = false;
            if (dir >= 0) close(dir);
        }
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
