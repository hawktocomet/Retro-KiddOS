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
        DimScreen,
        TurnScreenOff,
        TurnScreenOn
    };

    static constexpr auto kDimTimeout = std::chrono::seconds(10);
    static constexpr auto kInactivityTimeout = std::chrono::seconds(15);
    static constexpr auto kActiveLeaseTimeout = std::chrono::seconds(20);
    static constexpr auto kRetryDelay = std::chrono::seconds(1);

    void musicActive(TimePoint now) noexcept {
        active_ = true;
        display_state_ = DisplayState::Normal;
        restore_state_ = DisplayState::Normal;
        last_heartbeat_ = now;
        last_activity_ = now;
        retry_after_ = TimePoint{};
    }

    void heartbeat(TimePoint now) noexcept {
        if (active_)
            last_heartbeat_ = now;
    }

    Action musicInactive() noexcept {
        active_ = false;
        if (display_state_ == DisplayState::Normal)
            return Action::None;

        restore_state_ = display_state_;
        display_state_ = DisplayState::Normal;
        return Action::TurnScreenOn;
    }

    Action physicalActivity(TimePoint now) noexcept {
        if (!active_)
            return Action::None;

        last_activity_ = now;

        if (display_state_ == DisplayState::Normal)
            return Action::None;

        restore_state_ = display_state_;
        display_state_ = DisplayState::Normal;
        return Action::TurnScreenOn;
    }

    Action update(TimePoint now) noexcept {
        if (!active_)
            return Action::None;

        if (now - last_heartbeat_ >= kActiveLeaseTimeout) {
            active_ = false;
            if (display_state_ != DisplayState::Normal) {
                restore_state_ = display_state_;
                display_state_ = DisplayState::Normal;
                return Action::TurnScreenOn;
            }
            return Action::None;
        }

        if (retry_after_ != TimePoint{} && now < retry_after_)
            return Action::None;

        const auto idle = now - last_activity_;
        if (display_state_ == DisplayState::Normal && idle >= kDimTimeout) {
            display_state_ = DisplayState::Dimmed;
            return Action::DimScreen;
        }

        if (display_state_ == DisplayState::Dimmed &&
            idle >= kInactivityTimeout) {
            display_state_ = DisplayState::Off;
            return Action::TurnScreenOff;
        }

        return Action::None;
    }

    void actionSucceeded(Action action) noexcept {
        if (action == Action::TurnScreenOn)
            restore_state_ = DisplayState::Normal;
        retry_after_ = TimePoint{};
    }

    void actionFailed(Action action, TimePoint now) noexcept {
        if (action == Action::DimScreen &&
            display_state_ == DisplayState::Dimmed)
            display_state_ = DisplayState::Normal;
        else if (action == Action::TurnScreenOff &&
                 display_state_ == DisplayState::Off)
            display_state_ = DisplayState::Dimmed;
        else if (action == Action::TurnScreenOn &&
                 display_state_ == DisplayState::Normal)
            display_state_ = restore_state_;
        retry_after_ = now + kRetryDelay;
    }

    bool active() const noexcept { return active_; }
    bool screenOff() const noexcept { return display_state_ == DisplayState::Off; }
    bool screenDimmed() const noexcept {
        return display_state_ == DisplayState::Dimmed;
    }
    bool screenSuppressed() const noexcept {
        return display_state_ != DisplayState::Normal;
    }

private:
    enum class DisplayState { Normal, Dimmed, Off };

    bool active_ = false;
    DisplayState display_state_ = DisplayState::Normal;
    DisplayState restore_state_ = DisplayState::Normal;
    TimePoint last_heartbeat_{};
    TimePoint last_activity_{};
    TimePoint retry_after_{};
};

}  // namespace kiddos
