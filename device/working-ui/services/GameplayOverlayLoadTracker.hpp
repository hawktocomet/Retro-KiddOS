// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace KiddosGames {

// RetroArch loads LD_PRELOAD after exec. A gameplay control event can arrive
// while its dynamic loader is still mapping libraries, so a missing /proc map
// is provisional for a short bounded interval.
class GameplayOverlayLoadTracker {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    enum class State { Waiting, Loaded, Unavailable };

    explicit GameplayOverlayLoadTracker(TimePoint started = Clock::now())
        : started_(started) {}

    State observe(TimePoint now, bool mapped) noexcept {
        if (state_ != State::Waiting) return state_;
        if (mapped) {
            state_ = State::Loaded;
        } else if (now - started_ >= std::chrono::seconds(3)) {
            state_ = State::Unavailable;
        }
        return state_;
    }

    bool shouldCheck(TimePoint now) noexcept {
        if (state_ != State::Waiting ||
            (hasChecked_ && now - lastCheck_ <
                                std::chrono::milliseconds(50)))
            return false;
        hasChecked_ = true;
        lastCheck_ = now;
        return true;
    }

    State state() const noexcept { return state_; }

private:
    TimePoint started_;
    TimePoint lastCheck_{};
    State state_ = State::Waiting;
    bool hasChecked_ = false;
};

} // namespace KiddosGames
