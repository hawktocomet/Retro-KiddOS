// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <linux/input.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace KiddosServices {

enum class MediaPlaybackAction {
    None,
    TogglePause,
    SeekBackward,
    SeekForward,
};

// MPV 0.35's SDL gamepad input and SDL video output cannot both own SDL's
// events subsystem. KiddOS already reads this controller through evdev, so
// keep the familiar B and D-pad controls on that path instead.
inline constexpr MediaPlaybackAction mediaPlaybackActionForEvent(
    const input_event& event) {
    if (event.type != EV_KEY || event.value != 1)
        return MediaPlaybackAction::None;

    switch (event.code) {
    case BTN_EAST: return MediaPlaybackAction::TogglePause;
    case BTN_DPAD_LEFT: return MediaPlaybackAction::SeekBackward;
    case BTN_DPAD_RIGHT: return MediaPlaybackAction::SeekForward;
    default: return MediaPlaybackAction::None;
    }
}

inline constexpr const char* mpvCommandForMediaPlaybackAction(
    MediaPlaybackAction action) {
    switch (action) {
    case MediaPlaybackAction::TogglePause:
        return R"({"command":["cycle","pause"]})";
    case MediaPlaybackAction::SeekBackward:
        return R"({"command":["osd-bar","seek",-10]})";
    case MediaPlaybackAction::SeekForward:
        return R"({"command":["osd-bar","seek",10]})";
    case MediaPlaybackAction::None:
        return nullptr;
    }
    return nullptr;
}

inline constexpr const char* mpvPauseObserverCommand() {
    return R"({"command":["observe_property",17,"pause"]})";
}

inline constexpr const char* mpvPauseOverlayAddCommand() {
    return R"({"command":["osd-overlay",42,"ass-events","{\\an7\\pos(28,28)\\fs34\\bord3\\shad1\\1c&HFFFFFF&\\3c&H000000&}|| PAUSED"]})";
}

inline constexpr const char* mpvPauseOverlayRemoveCommand() {
    return R"({"command":["osd-overlay",42,"none",""]})";
}

inline bool parseMpvPauseStateValue(const std::string& response,
                                    bool& paused) {
    const std::size_t data = response.find("\"data\"");
    if (data == std::string::npos)
        return false;
    const std::size_t colon = response.find(':', data);
    if (colon == std::string::npos)
        return false;
    const std::size_t value = response.find_first_not_of(" \t\r\n", colon + 1);
    if (value == std::string::npos)
        return false;
    if (response.compare(value, 4, "true") == 0) {
        paused = true;
        return true;
    }
    if (response.compare(value, 5, "false") == 0) {
        paused = false;
        return true;
    }
    return false;
}

inline bool parseMpvPausePropertyChange(const std::string& response,
                                        bool& paused) {
    if (response.find(R"("event":"property-change")") ==
            std::string::npos ||
        response.find(R"("name":"pause")") == std::string::npos)
        return false;
    return parseMpvPauseStateValue(response, paused);
}

// Own a persistent MPV IPC client for the pause overlay. MPV 0.35 scopes
// osd-overlay objects to their creating IPC client, so the connection must
// remain open for the entire player session. The pause property observer
// keeps the overlay independent of temporary built-in OSD messages.
class MpvPauseOverlay {
public:
    using Clock = std::chrono::steady_clock;

    MpvPauseOverlay() = default;
    MpvPauseOverlay(const MpvPauseOverlay&) = delete;
    MpvPauseOverlay& operator=(const MpvPauseOverlay&) = delete;

    ~MpvPauseOverlay() { closeConnection(); }

    bool poll(const std::string& socketPath) {
        if (fd_ < 0) {
            const auto now = Clock::now();
            if (now < nextConnectAttempt_)
                return false;
            nextConnectAttempt_ = now + std::chrono::milliseconds(250);
            if (!connectAndObserve(socketPath))
                return false;
        }

        char buffer[2048];
        for (;;) {
            const ssize_t count = recv(fd_, buffer, sizeof(buffer), MSG_DONTWAIT);
            if (count > 0) {
                receiveBuffer_.append(buffer, static_cast<std::size_t>(count));
                if (receiveBuffer_.size() > 16384) {
                    closeConnection();
                    return false;
                }
                std::size_t newline = std::string::npos;
                while ((newline = receiveBuffer_.find('\n')) !=
                       std::string::npos) {
                    const std::string line = receiveBuffer_.substr(0, newline);
                    receiveBuffer_.erase(0, newline + 1);
                    processMessage(line);
                    if (fd_ < 0)
                        return false;
                }
                continue;
            }
            if (count == 0) {
                closeConnection();
                return false;
            }
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return true;
            closeConnection();
            return false;
        }
    }

private:
    bool connectAndObserve(const std::string& socketPath) {
        if (socketPath.size() >= sizeof(sockaddr_un::sun_path))
            return false;

        const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0)
            return false;

        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, socketPath.c_str(),
                     sizeof(address.sun_path) - 1);
        if (connect(fd, reinterpret_cast<sockaddr*>(&address),
                    sizeof(address)) != 0) {
            close(fd);
            return false;
        }

        fd_ = fd;
        receiveBuffer_.clear();
        havePauseState_ = false;
        if (!sendLine(mpvPauseObserverCommand())) {
            closeConnection();
            return false;
        }
        return true;
    }

    bool sendLine(const char* command) {
        if (fd_ < 0)
            return false;
        const std::string line = std::string(command) + '\n';
        std::size_t offset = 0;
        while (offset < line.size()) {
            const ssize_t sent = send(fd_, line.data() + offset,
                                     line.size() - offset, MSG_NOSIGNAL);
            if (sent < 0 && errno == EINTR)
                continue;
            if (sent <= 0)
                return false;
            offset += static_cast<std::size_t>(sent);
        }
        return true;
    }

    void processMessage(const std::string& message) {
        bool paused = false;
        if (!parseMpvPausePropertyChange(message, paused))
            return;
        if (havePauseState_ && pauseState_ == paused)
            return;

        havePauseState_ = true;
        pauseState_ = paused;
        const char* command = paused
            ? mpvPauseOverlayAddCommand()
            : mpvPauseOverlayRemoveCommand();
        if (!sendLine(command)) {
            std::fprintf(stderr,
                         "Kiddos: lost MPV pause-overlay IPC connection\n");
            closeConnection();
        }
    }

    void closeConnection() {
        if (fd_ >= 0)
            close(fd_);
        fd_ = -1;
        havePauseState_ = false;
        receiveBuffer_.clear();
    }

    int fd_ = -1;
    bool havePauseState_ = false;
    bool pauseState_ = false;
    Clock::time_point nextConnectAttempt_{};
    std::string receiveBuffer_;
};

class MediaPlaybackControls {
public:
    using Clock = std::chrono::steady_clock;

    MediaPlaybackAction handleEvent(const input_event& event,
                                    Clock::time_point now) {
        if (event.type != EV_KEY)
            return MediaPlaybackAction::None;

        if (event.code == BTN_DPAD_LEFT || event.code == BTN_DPAD_RIGHT) {
            const MediaPlaybackAction direction =
                event.code == BTN_DPAD_LEFT
                    ? MediaPlaybackAction::SeekBackward
                    : MediaPlaybackAction::SeekForward;

            if (event.value == 0) {
                if (heldSeek_ == direction)
                    heldSeek_ = MediaPlaybackAction::None;
                return MediaPlaybackAction::None;
            }
            if (event.value != 1 || heldSeek_ == direction)
                return MediaPlaybackAction::None;

            heldSeek_ = direction;
            nextRepeat_ = now + repeatDelay;
            return direction;
        }

        return mediaPlaybackActionForEvent(event);
    }

    MediaPlaybackAction repeatIfDue(Clock::time_point now) {
        if (heldSeek_ == MediaPlaybackAction::None || now < nextRepeat_)
            return MediaPlaybackAction::None;
        nextRepeat_ = now + repeatInterval;
        return heldSeek_;
    }

    void clearHeldSeek() {
        heldSeek_ = MediaPlaybackAction::None;
        nextRepeat_ = Clock::time_point{};
    }

    bool hasHeldSeek() const {
        return heldSeek_ != MediaPlaybackAction::None;
    }

    static constexpr auto repeatDelay = std::chrono::milliseconds(400);
    static constexpr auto repeatInterval = std::chrono::milliseconds(200);

private:
    MediaPlaybackAction heldSeek_ = MediaPlaybackAction::None;
    Clock::time_point nextRepeat_{};
};

} // namespace KiddosServices
