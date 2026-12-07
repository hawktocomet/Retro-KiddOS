// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "DoubleChordPolicy.hpp"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

namespace KiddosInput {

class GamepadChordMonitor {
public:
    using Clock = std::chrono::steady_clock;

    GamepadChordMonitor() = default;

    ~GamepadChordMonitor() {
        closeDevice();
    }

    GamepadChordMonitor(const GamepadChordMonitor&) = delete;
    GamepadChordMonitor& operator=(const GamepadChordMonitor&) = delete;

    void setPocketLocked(bool locked) noexcept {
        inputGate_.setLocked(locked);
        selectDown_ = false;
        startDown_ = false;
        chordWasDown_ = false;
        chordActivated_ = false;
        policy_ = DoubleChordPolicy{};
    }

    bool pollDoubleChord(bool enabled) {
        chordActivated_ = false;
        const bool discardEvents = inputGate_.shouldDiscardEvents(enabled);
        if (!enabled) {
            wasEnabled_ = false;
            selectDown_ = false;
            startDown_ = false;
            chordWasDown_ = false;
            policy_ = DoubleChordPolicy{};
        } else if (!wasEnabled_) {
            // Require fresh button presses after entering Now Playing.
            selectDown_ = false;
            startDown_ = false;
            chordWasDown_ = false;
            policy_ = DoubleChordPolicy{};
            wasEnabled_ = true;
        }

        if (enabled && fd_ < 0)
            tryOpenDevice();

        if (fd_ < 0)
            return false;

        input_event event{};

        while (true) {
            const ssize_t count = read(fd_, &event, sizeof(event));

            if (count < 0 && errno == EINTR)
                continue;

            if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                break;

            if (count != static_cast<ssize_t>(sizeof(event))) {
                closeDevice();
                break;
            }

            // Discard events while disabled. A held button must be released
            // and pressed again after Now Playing becomes active.
            if (!enabled || discardEvents || event.type != EV_KEY ||
                (event.value != 0 && event.value != 1))
                continue;

            if (event.code == BTN_TRIGGER_HAPPY1)
                selectDown_ = event.value == 1;
            else if (event.code == BTN_TRIGGER_HAPPY2)
                startDown_ = event.value == 1;
            else
                continue;

            const bool chordDown = selectDown_ && startDown_;
            if (chordDown && !chordWasDown_)
                chordActivated_ = true;
            chordWasDown_ = chordDown;

            if (policy_.update(selectDown_, startDown_, Clock::now()))
                return true;
        }

        return false;
    }

    bool available() const noexcept {
        return fd_ >= 0;
    }

    bool consumeChordActivation() noexcept {
        const bool activated = chordActivated_;
        chordActivated_ = false;
        return activated;
    }

private:
    void tryOpenDevice() {
        const auto now = Clock::now();
        if (now < nextDiscovery_)
            return;

        nextDiscovery_ = now + std::chrono::seconds(1);

        DIR* directory = opendir("/dev/input");
        if (!directory)
            return;

        while (dirent* entry = readdir(directory)) {
            if (std::strncmp(entry->d_name, "event", 5) != 0)
                continue;

            const std::string path =
                std::string("/dev/input/") + entry->d_name;
            const int candidate =
                open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);

            if (candidate < 0)
                continue;

            char name[256]{};
            if (ioctl(candidate, EVIOCGNAME(sizeof(name)), name) >= 0 &&
                std::strcmp(name, "GO-Super Gamepad") == 0) {
                fd_ = candidate;
                break;
            }

            close(candidate);
        }

        closedir(directory);
    }

    void closeDevice() {
        if (fd_ >= 0)
            close(fd_);

        fd_ = -1;
        selectDown_ = false;
        startDown_ = false;
        chordWasDown_ = false;
        policy_ = DoubleChordPolicy{};
    }

    int fd_ = -1;
    bool selectDown_ = false;
    bool startDown_ = false;
    bool chordWasDown_ = false;
    bool chordActivated_ = false;
    bool wasEnabled_ = false;
    PocketChordInputGate inputGate_;
    Clock::time_point nextDiscovery_{};
    DoubleChordPolicy policy_;
};

}  // namespace KiddosInput
