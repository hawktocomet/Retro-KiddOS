// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "GameControlOverlayRuntime.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace KiddosGames {

class GameControlCardSession {
public:
    explicit GameControlCardSession(
        const char* hookPath = GameControlOverlayRuntime::kSystemHookPath,
        const char* directoryTemplate = "/tmp/kiddos-system-control-XXXXXX")
        : hookPath_(hookPath ? hookPath : "") {
        const auto status = GameControlOverlayRuntime::activationStatus(
            hookPath_.c_str());
        if (!status.enabled) {
            if (status.errorNumber) {
                std::fprintf(stderr,
                    "KiddOS game overlay injection: enabled=no reason=%s "
                    "library=%s errno=%d (%s)\n",
                    status.reason, hookPath_.c_str(), status.errorNumber,
                    std::strerror(status.errorNumber));
            } else {
                std::fprintf(stderr,
                    "KiddOS game overlay injection: enabled=no reason=%s "
                    "library=%s\n",
                    status.reason, hookPath_.c_str());
            }
            return;
        }

        if (!directoryTemplate ||
            std::strlen(directoryTemplate) >= sizeof(directoryTemplate_)) {
            std::fprintf(stderr,
                "KiddOS game overlay injection: enabled=no "
                "reason=invalid-ipc-directory-template library=%s\n",
                hookPath_.c_str());
            return;
        }
        std::snprintf(directoryTemplate_, sizeof(directoryTemplate_), "%s",
                      directoryTemplate);
        char* directory = mkdtemp(directoryTemplate_);
        if (!directory) {
            const int error = errno;
            std::fprintf(stderr,
                "KiddOS game overlay injection: enabled=no "
                "reason=ipc-directory-create-failed library=%s "
                "errno=%d (%s)\n",
                hookPath_.c_str(), error, std::strerror(error));
            return;
        }
        std::snprintf(directory_, sizeof(directory_), "%s", directory);
        const int pathLength = std::snprintf(path_, sizeof(path_),
            "%s/card.rgba", directory_);
        const int pendingLength = std::snprintf(pendingPath_,
            sizeof(pendingPath_), "%s/card.rgba.next", directory_);
        if (pathLength < 0 || static_cast<std::size_t>(pathLength) >= sizeof(path_) ||
            pendingLength < 0 ||
            static_cast<std::size_t>(pendingLength) >= sizeof(pendingPath_)) {
            std::fprintf(stderr,
                "KiddOS game overlay injection: enabled=no "
                "reason=ipc-path-too-long library=%s\n",
                hookPath_.c_str());
            (void)rmdir(directory_);
            directory_[0] = '\0';
            path_[0] = '\0';
            pendingPath_[0] = '\0';
            return;
        }
        std::fprintf(stderr,
            "KiddOS game overlay injection: enabled=yes reason=default-on "
            "library=%s ipc=%s theme=rgba-card\n",
            hookPath_.c_str(), path_);
    }

    ~GameControlCardSession() noexcept {
        if (!enabled()) return;
        (void)unlink(path_);
        (void)unlink(pendingPath_);
        (void)rmdir(directory_);
    }

    GameControlCardSession(const GameControlCardSession&) = delete;
    GameControlCardSession& operator=(const GameControlCardSession&) = delete;

    bool enabled() const noexcept { return directory_[0] != '\0'; }
    const char* hookPath() const noexcept { return hookPath_.c_str(); }
    const char* path() const noexcept { return path_; }
    const char* pendingPath() const noexcept { return pendingPath_; }

    bool configureChild() const {
        if (!enabled()) return false;
        bool retained = false;
        std::string failure;
        if (!GameControlOverlayRuntime::configureChildEnvironment(
                path_, hookPath_.c_str(), &retained, &failure)) {
            std::fprintf(stderr,
                "KiddOS game overlay injection: prepared=no reason=%s "
                "library=%s ipc=%s\n",
                failure.c_str(), hookPath_.c_str(), path_);
            return false;
        }
        std::fprintf(stderr,
            "KiddOS game overlay injection: prepared=yes library=%s "
            "ipc=%s theme=rgba-card inherited-preload=%s\n",
            hookPath_.c_str(), path_, retained ? "retained" : "none");
        return true;
    }

    bool publishPixels(const std::string& pixels) const {
        if (!enabled()) return false;
        const int fd = open(pendingPath_, O_CREAT | O_EXCL | O_WRONLY |
                            O_CLOEXEC, 0600);
        if (fd < 0) return false;
        std::size_t offset = 0;
        bool ok = true;
        while (offset < pixels.size()) {
            const ssize_t count = write(fd, pixels.data() + offset,
                                        pixels.size() - offset);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) {
                ok = false;
                break;
            }
            offset += static_cast<std::size_t>(count);
        }
        if (ok && fsync(fd) != 0) ok = false;
        if (close(fd) != 0) ok = false;
        if (!ok) {
            (void)unlink(pendingPath_);
            return false;
        }
        if (rename(pendingPath_, path_) != 0) {
            (void)unlink(pendingPath_);
            return false;
        }
        return true;
    }

    void clear() const noexcept {
        if (enabled()) (void)unlink(path_);
    }

private:
    std::string hookPath_;
    char directoryTemplate_[128]{};
    char directory_[64]{};
    char path_[96]{};
    char pendingPath_[112]{};
};

inline int execWithGameControlOverlay(
    const GameControlCardSession& session, const char* executable,
    char* const arguments[]) {
    (void)session.configureChild();
    return execv(executable, arguments);
}

} // namespace KiddosGames
