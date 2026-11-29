// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>

namespace kiddos {

class MusicScreenTimeoutPolicy {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    enum class Action {
        None,
        TurnScreenOff,
        TurnScreenOn
    };

    static constexpr auto kInactivityTimeout = std::chrono::seconds(15);
    static constexpr auto kActiveLeaseTimeout = std::chrono::seconds(20);

    void musicActive(TimePoint now) noexcept {
        active_ = true;
        screen_off_ = false;
        last_heartbeat_ = now;
        last_activity_ = now;
    }

    void heartbeat(TimePoint now) noexcept {
        if (active_)
            last_heartbeat_ = now;
    }

    Action musicInactive() noexcept {
        active_ = false;
        if (!screen_off_)
            return Action::None;

        screen_off_ = false;
        return Action::TurnScreenOn;
    }

    Action physicalActivity(TimePoint now) noexcept {
        if (!active_)
            return Action::None;

        last_activity_ = now;

        if (!screen_off_)
            return Action::None;

        screen_off_ = false;
        return Action::TurnScreenOn;
    }

    Action update(TimePoint now) noexcept {
        if (!active_)
            return Action::None;

        if (now - last_heartbeat_ >= kActiveLeaseTimeout) {
            active_ = false;
            if (screen_off_) {
                screen_off_ = false;
                return Action::TurnScreenOn;
            }
            return Action::None;
        }

        if (!screen_off_ &&
            now - last_activity_ >= kInactivityTimeout) {
            screen_off_ = true;
            return Action::TurnScreenOff;
        }

        return Action::None;
    }

    bool active() const noexcept { return active_; }
    bool screenOff() const noexcept { return screen_off_; }

private:
    bool active_ = false;
    bool screen_off_ = false;
    TimePoint last_heartbeat_{};
    TimePoint last_activity_{};
};

}  // namespace kiddos
