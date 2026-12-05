// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosApp {

class MusicSeekGesture {
public:
    using Clock = std::chrono::steady_clock;
    enum class Action { None, PreviousTrack, NextTrack, SeekBackward, SeekForward };

    void press(int direction, Clock::time_point now) {
        if ((direction != -1 && direction != 1) || active_) return;
        active_ = true;
        direction_ = direction;
        startedAt_ = now;
        lastSeekAt_ = now;
        seeking_ = false;
    }

    Action poll(Clock::time_point now) {
        if (!active_ || now - startedAt_ < holdThreshold_) return Action::None;
        if (seeking_ && now - lastSeekAt_ < seekRepeat_) return Action::None;
        seeking_ = true;
        lastSeekAt_ = now;
        return direction_ < 0 ? Action::SeekBackward : Action::SeekForward;
    }

    Action release(Clock::time_point) {
        if (!active_) return Action::None;
        const Action action = seeking_ ? Action::None
            : (direction_ < 0 ? Action::PreviousTrack : Action::NextTrack);
        cancel();
        return action;
    }

    void cancel() {
        active_ = false;
        seeking_ = false;
        direction_ = 0;
    }

private:
    static constexpr auto holdThreshold_ = std::chrono::milliseconds(450);
    static constexpr auto seekRepeat_ = std::chrono::milliseconds(450);
    bool active_ = false;
    bool seeking_ = false;
    int direction_ = 0;
    Clock::time_point startedAt_{};
    Clock::time_point lastSeekAt_{};
};

} // namespace KiddosApp
