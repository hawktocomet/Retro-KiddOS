// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstring>

namespace KiddosServices {

class HardwareServiceClient {
public:
    void musicActive() const noexcept {
        sendMessage("MUSIC_ACTIVE");
    }

    void musicInactive() const noexcept {
        sendMessage("MUSIC_INACTIVE");
    }

    void reloadAudioSettings() const noexcept {
        sendMessage("RELOAD_AUDIO");
    }

    void reloadBrightnessSettings() const noexcept {
        sendMessage("RELOAD_BRIGHTNESS");
    }

private:
    static void sendMessage(const char* message) noexcept {
        const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0)
            return;

        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        constexpr const char* path = "/tmp/kiddos-hardware.sock";
        std::strncpy(address.sun_path, path, sizeof(address.sun_path) - 1);

        (void)sendto(fd, message, std::strlen(message), MSG_DONTWAIT,
                     reinterpret_cast<const sockaddr*>(&address),
                     sizeof(address));
        close(fd);
    }
};

}  // namespace KiddosServices
