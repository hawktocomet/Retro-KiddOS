// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <string>
#include <utility>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

namespace kiddos {

class BrightnessLimitStore {
public:
    explicit BrightnessLimitStore(std::string path =
        "/storage/.config/kiddos/brightness-limit.conf")
        : path_(std::move(path)) {}

    bool loadOrDefault(int& maximum) const {
        const int lock = lockFile(LOCK_SH);
        if (lock < 0) return false;
        std::ifstream input(path_);
        if (!input) {
            const bool missing = access(path_.c_str(), F_OK) != 0 && errno == ENOENT;
            unlock(lock);
            if (missing) maximum = 100;
            return missing;
        }
        std::string line;
        bool version = false;
        bool value = false;
        int parsed = -1;
        bool ok = true;
        while (std::getline(input, line)) {
            if (line == "version=1") {
                if (version) ok = false;
                version = true;
            } else if (line.rfind("maximum=", 0) == 0) {
                if (value) { ok = false; break; }
                const std::string number = line.substr(8);
                char* end = nullptr;
                errno = 0;
                const long result = std::strtol(number.c_str(), &end, 10);
                if (errno || end == number.c_str() || *end ||
                    result < 10 || result > 100 || result % 10 != 0) {
                    ok = false;
                    break;
                }
                parsed = static_cast<int>(result);
                value = true;
            } else if (!line.empty()) {
                ok = false;
                break;
            }
        }
        ok = ok && input.eof() && version && value;
        unlock(lock);
        if (ok) maximum = parsed;
        return ok;
    }

    bool save(int maximum) const {
        if (maximum < 10 || maximum > 100 || maximum % 10 != 0)
            return false;
        std::error_code ec;
        std::filesystem::create_directories(
            std::filesystem::path(path_).parent_path(), ec);
        if (ec) return false;
        const int lock = lockFile(LOCK_EX);
        if (lock < 0) return false;
        const std::string temporary = path_ + ".tmp." +
                                      std::to_string(getpid());
        const int fd = open(temporary.c_str(), O_CREAT | O_EXCL | O_WRONLY |
                            O_CLOEXEC, 0600);
        if (fd < 0) { unlock(lock); return false; }
        const std::string contents = "version=1\nmaximum=" +
            std::to_string(maximum) + "\n";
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
        unlock(lock);
        return ok;
    }

private:
    std::string path_;
    int lockFile(int operation) const {
        const std::string lockPath = path_ + ".lock";
        const int fd = open(lockPath.c_str(), O_CREAT | O_RDWR | O_CLOEXEC,
                            0600);
        if (fd < 0) return -1;
        if (flock(fd, operation) != 0) { close(fd); return -1; }
        return fd;
    }
    static void unlock(int fd) { (void)flock(fd, LOCK_UN); close(fd); }
};

} // namespace kiddos
