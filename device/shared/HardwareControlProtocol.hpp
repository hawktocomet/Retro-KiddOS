// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace KiddosControl {

constexpr const char* kUiSocketPath = "/tmp/kiddos-ui-control.sock";

enum class EventKind { Home, Brightness, Audio, Pocket };

struct Event {
    EventKind kind = EventKind::Home;
    int value = 0;
    int maximum = 0;
    bool muted = false;
};

inline bool parseEvent(const char* message, Event& event) noexcept {
    if (std::strcmp(message, "HOME") == 0) {
        event.kind = EventKind::Home;
        return true;
    }
    int pocketed = 0;
    if (std::sscanf(message, "POCKET %d", &pocketed) == 1 &&
        (pocketed == 0 || pocketed == 1)) {
        event = {EventKind::Pocket, pocketed, 0, false};
        return true;
    }
    int value = 0;
    if (std::sscanf(message, "BRIGHTNESS %d", &value) == 1) {
        event = {EventKind::Brightness, value, 0, false};
        return true;
    }
    int maximum = 0;
    int muted = 0;
    if (std::sscanf(message, "AUDIO %d %d %d", &value, &maximum,
                    &muted) == 3 && (muted == 0 || muted == 1)) {
        event = {EventKind::Audio, value, maximum, muted != 0};
        return true;
    }
    return false;
}

inline bool sendUiMessage(const char* message) noexcept {
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return false;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    std::strncpy(address.sun_path, kUiSocketPath,
                 sizeof(address.sun_path) - 1);
    const bool sent = sendto(fd, message, std::strlen(message), MSG_DONTWAIT,
        reinterpret_cast<const sockaddr*>(&address), sizeof(address)) >= 0;
    close(fd);
    return sent;
}

inline bool sendAudio(int volume, int maximum, bool muted) noexcept {
    char message[64];
    std::snprintf(message, sizeof(message), "AUDIO %d %d %d", volume,
                  maximum, muted ? 1 : 0);
    return sendUiMessage(message);
}

}  // namespace KiddosControl
