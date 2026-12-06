// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <chrono>
#include <cstdint>

namespace KiddosControl {

class MusicPocketPolicy {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    enum class Action {
        None,
        EnterPocket,
        RestoreDisplay,
        RequestPowerAction
    };

    static constexpr auto kLongPressThreshold = std::chrono::milliseconds(1500);

    void beginMusicSession() noexcept {
        active_ = true;
        pocketed_ = false;
        resetPowerKey();
    }

    Action endMusicSession() noexcept {
        const Action action = pocketed_ ? Action::RestoreDisplay : Action::None;
        active_ = false;
        resetPowerKey();
        return action;
    }

    // Called with EV_KEY values from the dedicated rk8xx power-key node.
    // A short press toggles Pocket Mode on release. A deliberate hold retains
    // the configured system power action, which the service dispatches.
    Action observePowerKey(int value, TimePoint now) noexcept {
        if (!active_)
            return Action::None;

        if (value == 1) {
            if (!powerKeyDown_) {
                powerKeyDown_ = true;
                longPressHandled_ = false;
                powerKeyPressedAt_ = now;
            }
            return Action::None;
        }

        if (value == 0 && powerKeyDown_) {
            const auto held = now - powerKeyPressedAt_;
            powerKeyDown_ = false;
            if (longPressHandled_ || held >= kLongPressThreshold) {
                longPressHandled_ = false;
                return Action::None;
            }
            return pocketed_ ? Action::RestoreDisplay : Action::EnterPocket;
        }

        // Kernel repeat events are handled by poll(), so they cannot
        // accidentally turn a held power key into repeated toggles.
        return Action::None;
    }

    Action poll(TimePoint now) noexcept {
        if (!active_ || !powerKeyDown_ || longPressHandled_ ||
            now - powerKeyPressedAt_ < kLongPressThreshold)
            return Action::None;

        longPressHandled_ = true;
        powerKeyDown_ = false;
        return Action::RequestPowerAction;
    }

    void setPocketed(bool pocketed) noexcept {
        pocketed_ = active_ && pocketed;
    }

    void resetAfterServiceRestart() noexcept {
        active_ = false;
        pocketed_ = false;
        resetPowerKey();
    }

    bool active() const noexcept { return active_; }
    bool pocketed() const noexcept { return pocketed_; }

    static constexpr bool allowsJoystickButton(bool pocketed,
                                                std::uint8_t button) noexcept {
        return !pocketed || button == 4 || button == 5;
    }

    static constexpr bool allowsHatMotion(bool pocketed) noexcept {
        return !pocketed;
    }

private:
    void resetPowerKey() noexcept {
        powerKeyDown_ = false;
        longPressHandled_ = false;
        powerKeyPressedAt_ = TimePoint{};
    }

    bool active_ = false;
    bool pocketed_ = false;
    bool powerKeyDown_ = false;
    bool longPressHandled_ = false;
    TimePoint powerKeyPressedAt_{};
};

}  // namespace KiddosControl
