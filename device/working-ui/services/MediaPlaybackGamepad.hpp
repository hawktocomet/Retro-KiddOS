// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <linux/input.h>
#include <chrono>

namespace KiddosServices {

enum class MediaPlaybackAction {
    None,
    ExitPlayback,
    TogglePause,
    SeekBackward,
    SeekForward,
};

// MPV 0.35's SDL gamepad input and SDL video output cannot both own SDL's
// events subsystem. KiddOS reads this controller through evdev instead.
inline constexpr MediaPlaybackAction mediaPlaybackActionForEvent(
    const input_event& event) {
    if (event.type != EV_KEY || event.value != 1)
        return MediaPlaybackAction::None;

    switch (event.code) {
    case BTN_EAST: return MediaPlaybackAction::TogglePause;
    case BTN_SOUTH: return MediaPlaybackAction::ExitPlayback;
    case BTN_DPAD_LEFT: return MediaPlaybackAction::SeekBackward;
    case BTN_DPAD_RIGHT: return MediaPlaybackAction::SeekForward;
    default: return MediaPlaybackAction::None;
    }
}

inline constexpr const char* mpvCommandForMediaPlaybackAction(
    MediaPlaybackAction action) {
    switch (action) {
    case MediaPlaybackAction::ExitPlayback:
        return nullptr; // The launcher performs a graceful MPV quit.
    case MediaPlaybackAction::TogglePause:
        return R"({"command":["cycle","pause"]})";
    case MediaPlaybackAction::SeekBackward:
        return R"({"command":["seek",-10]})";
    case MediaPlaybackAction::SeekForward:
        return R"({"command":["seek",10]})";
    case MediaPlaybackAction::None:
        return nullptr;
    }
    return nullptr;
}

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

        if (event.code == BTN_SOUTH) {
            if (event.value == 1 && !exitButtonDown_) {
                exitButtonDown_ = true;
                return MediaPlaybackAction::ExitPlayback;
            }
            if (event.value == 0) exitButtonDown_ = false;
            return MediaPlaybackAction::None;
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
    bool exitButtonDown_ = false;
    MediaPlaybackAction heldSeek_ = MediaPlaybackAction::None;
    Clock::time_point nextRepeat_{};
};

} // namespace KiddosServices
