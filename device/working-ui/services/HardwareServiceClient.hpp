// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>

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

    // RetroArch must not race hardware-service initialization or a stale ALSA
    // route gain. Wait for the service to restore and verify the saved,
    // parent-capped volume while its output guard is closed.
    bool prepareGameplayAudio(
            std::chrono::milliseconds timeout = std::chrono::seconds(3)) const noexcept {
        const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return false;

        sockaddr_un local{};
        local.sun_family = AF_UNIX;
        const auto nonce = std::chrono::steady_clock::now()
            .time_since_epoch().count();
        char localName[sizeof(local.sun_path) - 1]{};
        const int nameLength = std::snprintf(localName, sizeof(localName),
            "kiddos-game-audio-%ld-%lld", static_cast<long>(getpid()),
            static_cast<long long>(nonce));
        if (nameLength <= 0 ||
            static_cast<std::size_t>(nameLength) >= sizeof(localName)) {
            close(fd);
            return false;
        }
        local.sun_path[0] = '\0';
        std::memcpy(local.sun_path + 1, localName,
                    static_cast<std::size_t>(nameLength));
        if (bind(fd, reinterpret_cast<const sockaddr*>(&local),
                 sizeof(local)) != 0) {
            close(fd);
            return false;
        }

        sockaddr_un server{};
        server.sun_family = AF_UNIX;
        const std::string path = hardwareSocketPath();
        if (path.empty() || path.size() >= sizeof(server.sun_path)) {
            close(fd);
            return false;
        }
        std::memcpy(server.sun_path, path.c_str(), path.size() + 1);
        constexpr char request[] = "PREPARE_GAME_AUDIO";
        if (sendto(fd, request, sizeof(request) - 1, 0,
                   reinterpret_cast<const sockaddr*>(&server),
                   sizeof(server)) != static_cast<ssize_t>(sizeof(request) - 1)) {
            close(fd);
            return false;
        }

        pollfd descriptor{fd, POLLIN, 0};
        const auto count = std::clamp<long long>(timeout.count(), 0, 10000);
        int result;
        do {
            result = poll(&descriptor, 1, static_cast<int>(count));
        } while (result < 0 && errno == EINTR);
        char response[64]{};
        const ssize_t received = result > 0 && (descriptor.revents & POLLIN)
            ? recv(fd, response, sizeof(response) - 1, 0) : -1;
        close(fd);
        return received == 16 &&
               std::memcmp(response, "GAME_AUDIO_READY", 16) == 0;
    }

private:
    static std::string hardwareSocketPath() {
        const char* configured = std::getenv("KIDDOS_HARDWARE_SOCKET");
        return configured && configured[0]
            ? configured : "/tmp/kiddos-hardware.sock";
    }

    static void sendMessage(const char* message) noexcept {
        const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0)
            return;

        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        const std::string path = hardwareSocketPath();
        if (path.empty() || path.size() >= sizeof(address.sun_path)) {
            close(fd);
            return;
        }
        std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

        (void)sendto(fd, message, std::strlen(message), MSG_DONTWAIT,
                     reinterpret_cast<const sockaddr*>(&address),
                     sizeof(address));
        close(fd);
    }
};

}  // namespace KiddosServices
