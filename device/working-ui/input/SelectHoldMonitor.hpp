// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "SelectHoldPolicy.hpp"

#include <cerrno>
#include <climits>
#include <chrono>
#include <cstring>
#include <array>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <bitset>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>

namespace KiddosInput {

class SelectHoldMonitor {
public:
    using Clock = SelectHoldPolicy::Clock;

    SelectHoldMonitor() = default;
    ~SelectHoldMonitor() { closeDevice(); }
    SelectHoldMonitor(const SelectHoldMonitor&) = delete;
    SelectHoldMonitor& operator=(const SelectHoldMonitor&) = delete;

    bool pollHomeRequest(Clock::time_point now = Clock::now(),
                         bool enabled = true) {
        if (!enabled) policy_.reset();
        if (fd_ < 0) tryOpenDevice(enabled);
        if (fd_ >= 0) {
            input_event event{};
            while (true) {
                const ssize_t count = read(fd_, &event, sizeof(event));
                if (count < 0 && errno == EINTR) continue;
                if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                    break;
                if (count != static_cast<ssize_t>(sizeof(event))) {
                    closeDevice();
                    break;
                }
                if (event.type == EV_KEY && event.code <= KEY_MAX) {
                    if (event.value == 1)
                        pressed_.set(event.code);
                    else if (event.value == 0)
                        pressed_.reset(event.code);
                }
                if (event.type == EV_KEY &&
                    event.code == SelectHoldPolicy::selectEventCode) {
                    if (!enabled) {
                        continue;
                    }
                    if (eventGate_.ignoreEvent(event.value)) continue;
                }
                if (enabled) policy_.observeEvent(event, now);
            }
        }
        if (!enabled) {
            policy_.reset();
            eventGate_.update(false,
                pressed_.test(SelectHoldPolicy::selectEventCode));
            return false;
        }
        eventGate_.update(true,
            pressed_.test(SelectHoldPolicy::selectEventCode));
        return policy_.pollHomeRequest(now, enabled);
    }

    bool available() const noexcept { return fd_ >= 0; }
    bool selectDown() const noexcept { return policy_.selectDown(); }
    bool triggered() const noexcept { return policy_.triggered(); }
    bool overlayActive(Clock::time_point now = Clock::now()) const noexcept {
        return policy_.overlayActive(now);
    }
    bool anyButtonDown() const noexcept { return pressed_.any(); }
    unsigned progressPercent(Clock::time_point now = Clock::now()) const {
        return policy_.progressPercent(now);
    }
    SelectHoldOverlayState overlayState(
        Clock::time_point now = Clock::now(),
        bool enabled = true) const noexcept {
        return policy_.overlayState(now, enabled);
    }

    void resetHold() noexcept { policy_.reset(); }

private:
    void tryOpenDevice(bool enabled) {
        const auto now = Clock::now();
        if (now < nextDiscovery_) return;
        nextDiscovery_ = now + std::chrono::seconds(1);

        DIR* directory = opendir("/dev/input");
        if (!directory) return;
        while (dirent* entry = readdir(directory)) {
            if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
            const std::string path =
                std::string("/dev/input/") + entry->d_name;
            const int candidate =
                open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (candidate < 0) continue;
            char name[256]{};
            if (ioctl(candidate, EVIOCGNAME(sizeof(name)), name) >= 0 &&
                std::strcmp(name, "GO-Super Gamepad") == 0) {
                fd_ = candidate;
                constexpr std::size_t wordBits = sizeof(unsigned long) * CHAR_BIT;
                std::array<unsigned long, (KEY_MAX + 1 + wordBits - 1) /
                    wordBits> keyBits{};
                if (ioctl(fd_, EVIOCGKEY(sizeof(keyBits)),
                          keyBits.data()) >= 0) {
                    for (unsigned code = 0; code <= KEY_MAX; ++code) {
                        if ((keyBits[code / wordBits] &
                             (1UL << (code % wordBits))) != 0)
                            pressed_.set(code);
                    }
                    eventGate_.update(enabled,
                        pressed_.test(SelectHoldPolicy::selectEventCode));
                    if (enabled && !eventGate_.waitingForRelease() &&
                        pressed_.test(SelectHoldPolicy::selectEventCode)) {
                        input_event select{};
                        select.type = EV_KEY;
                        select.code = SelectHoldPolicy::selectEventCode;
                        select.value = 1;
                        policy_.observeEvent(select, Clock::now());
                    }
                }
                break;
            }
            close(candidate);
        }
        closedir(directory);
    }

    void closeDevice() {
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
        policy_.reset();
        pressed_.reset();
        nextDiscovery_ = Clock::now() + std::chrono::seconds(1);
    }

    int fd_ = -1;
    Clock::time_point nextDiscovery_{};
    SelectHoldPolicy policy_;
    SelectHoldEventGate eventGate_;
    std::bitset<KEY_MAX + 1> pressed_;
};

} // namespace KiddosInput
