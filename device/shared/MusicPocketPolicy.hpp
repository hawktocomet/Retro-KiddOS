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

    enum class PowerKeyDecision {
        Inactive,
        PressStarted,
        DuplicatePress,
        ReleaseWithoutPress,
        ReleaseAfterLongHold,
        LongPressRelease,
        ShortPressGuardSuppressed,
        ShortPressAcceptedEnter,
        ShortPressAcceptedRestore,
        KernelRepeat,
        IgnoredValue,
        LongHoldAction
    };

    struct PowerKeyObservation {
        Action action = Action::None;
        PowerKeyDecision decision = PowerKeyDecision::Inactive;
        bool hasPressDuration = false;
        std::chrono::milliseconds pressDuration{};
        bool hasGuardElapsed = false;
        std::chrono::milliseconds guardElapsed{};
    };

    static constexpr auto kLongPressThreshold = std::chrono::milliseconds(1500);
    static constexpr auto kShortPressGuard = std::chrono::seconds(1);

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
        return observePowerKeyDetailed(value, now).action;
    }

    PowerKeyObservation observePowerKeyDetailed(int value,
                                               TimePoint now) noexcept {
        PowerKeyObservation result;
        if (!active_) {
            result.decision = PowerKeyDecision::Inactive;
            return result;
        }

        if (value == 1) {
            if (!powerKeyDown_) {
                powerKeyDown_ = true;
                longPressHandled_ = false;
                powerKeyPressedAt_ = now;
                result.decision = PowerKeyDecision::PressStarted;
            } else {
                result.decision = PowerKeyDecision::DuplicatePress;
                result.hasPressDuration = true;
                result.pressDuration = std::chrono::duration_cast<
                    std::chrono::milliseconds>(now - powerKeyPressedAt_);
            }
            return result;
        }

        if (value == 0 && powerKeyDown_) {
            const auto held = now - powerKeyPressedAt_;
            powerKeyDown_ = false;
            result.hasPressDuration = true;
            result.pressDuration = std::chrono::duration_cast<
                std::chrono::milliseconds>(held);
            if (longPressHandled_ || held >= kLongPressThreshold) {
                longPressHandled_ = false;
                result.decision = PowerKeyDecision::LongPressRelease;
                return result;
            }
            if (hasShortPressTime_) {
                const auto elapsed = now - lastShortPressAt_;
                result.hasGuardElapsed = true;
                result.guardElapsed = std::chrono::duration_cast<
                    std::chrono::milliseconds>(elapsed);
                if (elapsed < kShortPressGuard) {
                    result.decision =
                        PowerKeyDecision::ShortPressGuardSuppressed;
                    return result;
                }
            }

            lastShortPressAt_ = now;
            hasShortPressTime_ = true;
            if (pocketed_) {
                result.action = Action::RestoreDisplay;
                result.decision = PowerKeyDecision::ShortPressAcceptedRestore;
            } else {
                result.action = Action::EnterPocket;
                result.decision = PowerKeyDecision::ShortPressAcceptedEnter;
            }
            return result;
        }

        if (value == 0) {
            result.decision = longPressHandled_
                ? PowerKeyDecision::ReleaseAfterLongHold
                : PowerKeyDecision::ReleaseWithoutPress;
            return result;
        }

        if (value == 2) {
            // Kernel repeat events are handled by poll(), so they cannot
            // accidentally turn a held power key into repeated toggles.
            result.decision = PowerKeyDecision::KernelRepeat;
            if (powerKeyDown_ || longPressHandled_) {
                result.hasPressDuration = true;
                result.pressDuration = std::chrono::duration_cast<
                    std::chrono::milliseconds>(now - powerKeyPressedAt_);
            }
            return result;
        }

        result.decision = PowerKeyDecision::IgnoredValue;
        return result;
    }

    Action poll(TimePoint now) noexcept {
        return pollPowerKeyDetailed(now).action;
    }

    PowerKeyObservation pollPowerKeyDetailed(TimePoint now) noexcept {
        PowerKeyObservation result;
        if (!active_ || !powerKeyDown_ || longPressHandled_ ||
            now - powerKeyPressedAt_ < kLongPressThreshold)
            return result;

        longPressHandled_ = true;
        powerKeyDown_ = false;
        result.action = Action::RequestPowerAction;
        result.decision = PowerKeyDecision::LongHoldAction;
        result.hasPressDuration = true;
        result.pressDuration = std::chrono::duration_cast<
            std::chrono::milliseconds>(now - powerKeyPressedAt_);
        return result;
    }

    void setPocketed(bool pocketed) noexcept {
        // Automatic screen inactivity can lock the music UI even when the
        // power-key input device is temporarily unavailable.
        pocketed_ = pocketed;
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

    static constexpr bool allowsMuteToggle(bool pocketed) noexcept {
        return !pocketed;
    }

    static constexpr bool allowsSelectHold(bool pocketed) noexcept {
        return !pocketed;
    }

    // Keep the hardware power-key listener alive after music exits to Home
    // while Pocket Mode still owns a dark display. The next physical switch
    // press restores the display and the UI then ends the session.
    static constexpr bool needsServiceSession(bool musicScreen,
                                              bool pocketed,
                                              bool applicationRunning) noexcept {
        return applicationRunning && (musicScreen || pocketed);
    }

private:
    void resetPowerKey() noexcept {
        powerKeyDown_ = false;
        longPressHandled_ = false;
        powerKeyPressedAt_ = TimePoint{};
        hasShortPressTime_ = false;
        lastShortPressAt_ = TimePoint{};
    }

    bool active_ = false;
    bool pocketed_ = false;
    bool powerKeyDown_ = false;
    bool longPressHandled_ = false;
    TimePoint powerKeyPressedAt_{};
    bool hasShortPressTime_ = false;
    TimePoint lastShortPressAt_{};
};

}  // namespace KiddosControl
