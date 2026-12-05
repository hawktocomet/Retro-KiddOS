// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "../../shared/HardwareControlProtocol.hpp"

#include <fcntl.h>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace KiddosControl {

class HardwareControlChannel {
public:
    HardwareControlChannel() = default;
    ~HardwareControlChannel() { close(); }
    HardwareControlChannel(const HardwareControlChannel&) = delete;
    HardwareControlChannel& operator=(const HardwareControlChannel&) = delete;

    bool open() noexcept {
        if (fd_ >= 0)
            return true;
        fd_ = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (fd_ < 0)
            return false;

        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, kUiSocketPath,
                     sizeof(address.sun_path) - 1);
        (void)unlink(kUiSocketPath);
        if (bind(fd_, reinterpret_cast<sockaddr*>(&address),
                 sizeof(address)) != 0 || chmod(kUiSocketPath, 0600) != 0) {
            close();
            return false;
        }
        ownsPath_ = true;
        return true;
    }

    int descriptor() const noexcept { return fd_; }

    bool receive(Event& event) noexcept {
        if (fd_ < 0)
            return false;
        char message[128];
        for (;;) {
            const ssize_t count = recv(fd_, message, sizeof(message) - 1,
                                       MSG_DONTWAIT);
            if (count < 0) {
                if (errno == EINTR)
                    continue;
                return false;
            }
            message[count] = '\0';
            if (parseEvent(message, event))
                return true;
        }
    }

    void close() noexcept {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
        if (ownsPath_) {
            (void)unlink(kUiSocketPath);
            ownsPath_ = false;
        }
    }

private:
    int fd_ = -1;
    bool ownsPath_ = false;
};

}  // namespace KiddosControl
